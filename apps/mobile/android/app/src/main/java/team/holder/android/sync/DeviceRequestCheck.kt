package team.holder.android.sync

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.MainActivity
import team.holder.android.R
import team.holder.android.git.github.DeviceRequestIssue
import team.holder.android.git.github.DeviceRequestStore
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.PendingDeviceRecords
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo

/** Opens a project's Contributors page, where its devices are; the project's ID is in
 * [EXTRA_PROJECT_ID]. The action's name is from when they were on the Sync page: kept, so a
 * notification already shown still opens. */
const val ACTION_OPEN_PROJECT_CONTRIBUTORS = "team.holder.android.action.OPEN_PROJECT_SYNC"
const val EXTRA_PROJECT_ID = "team.holder.android.extra.PROJECT_ID"

private const val CHECK_INTERVAL_MS = 5 * 60_000L
private const val CHANNEL_ID = "device_requests"

/** The owner's side of device requests, from background sync: finds open requests on the
 * repositories this account can add devices to, and either notifies about each new one or, where
 * the owner turned on automatic approval, adds it with the same checks as the Contributors page. It
 * also removes recorded devices whose requester can no longer push there. */
object DeviceRequestCheck {
    suspend fun run(context: Context, projects: List<HolderProject>, now: Long = System.currentTimeMillis()) {
        // Devices already added whose record failed: every run, as their keys are already live.
        val known = projects.map { it.projectId }.toSet()
        // A project removed from this device keeps its queue: it can be imported again, and
        // its keys stay live meanwhile.
        for (projectId in PendingDeviceRecords.projects(context)) {
            if (projectId in known) GitHubConnection.recordPendingDevices(context, projectId)
        }
        val github = projects.mapNotNull { project -> project.gitRemoteUrl?.let(::parseGitHubOwnerRepo)?.let { project to it } }
        if (github.isEmpty() || !DeviceRequestStore.takeCheck(context, now, CHECK_INTERVAL_MS)) return
        if (GitHubConnection.status(context) !is GitHubStatus.Connected) return

        val notified = DeviceRequestStore.notified(context)
        val keep = mutableSetOf<String>()
        for ((project, ownerRepo) in github) {
            val (owner, repo) = ownerRepo
            val repository = "$owner/$repo"
            val access = (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value
            val requests = if (access == RepositoryAccess.Admin) {
                (GitHubConnection.openDeviceRequests(context, owner, repo) as? GitHubResult.Success)?.value
            } else {
                null
            }
            if (access == RepositoryAccess.Admin) removeLostDevices(context, project, repository)
            if (requests == null) {
                // Not checked this time: keep what was notified for this repository.
                keep += notified.filter { it.startsWith("$repository#", ignoreCase = true) }
                continue
            }
            for (issue in requests) {
                val key = "${issue.repository}#${issue.number}"
                if (issue.request != null && DeviceRequestStore.autoApprove(context, project.projectId, repository)) {
                    when (val outcome = GitHubConnection.approveDeviceRequest(context, project.projectId, issue, requireUnedited = true)) {
                        is GitHubConnection.ApproveOutcome.Added, is GitHubConnection.ApproveOutcome.AddedNotClosed -> {
                            notifyAdded(context, project, issue)
                            continue
                        }
                        // Not added: the owner decides, as without automatic approval.
                        is GitHubConnection.ApproveOutcome.NotAllowed, GitHubConnection.ApproveOutcome.Unreadable,
                        GitHubConnection.ApproveOutcome.Changed, GitHubConnection.ApproveOutcome.Edited,
                        // Added but not recorded: the request stays open, and the next check retries.
                        is GitHubConnection.ApproveOutcome.AddedNotRecorded,
                        is GitHubConnection.ApproveOutcome.Failed,
                        -> Unit
                    }
                }
                // Recorded only once a notification was really shown, so turning notifications
                // on later still brings it up.
                if (key in notified || notifyRequest(context, project, issue)) keep += key
            }
        }
        DeviceRequestStore.setNotified(context, keep)
    }

    /** Removes the devices of [project] on [repository] whose key, by its title on GitHub, was
     * added for an account that can't push there any more; anything GitHub can't answer is left
     * for the next check. A key whose title names no account is only removed by hand. */
    private suspend fun removeLostDevices(context: Context, project: HolderProject, repository: String) {
        val devices = runCatching { HolderNative.listProjectDevices(project.projectId) }.getOrNull() ?: return
        val (owner, repo) = repository.split('/', limit = 2)
        for (device in devices) {
            // Another repository's key, or a name that isn't one: not this repository's to judge.
            if (!repository.equals(GitHubConnection.deviceRepository(device, repository), ignoreCase = true)) continue
            val target = GitHubConnection.DeviceKeyTarget(owner, repo, device.deployKeyId)
            val lost = when (val access = GitHubConnection.deviceAccess(context, owner, repo, device)) {
                is GitHubConnection.DeviceAccess.Lost -> access
                // Its key is already gone, so only the record is left to tidy.
                GitHubConnection.DeviceAccess.KeyGone -> {
                    GitHubConnection.removeDevice(context, project.projectId, target)
                    continue
                }
                else -> continue
            }
            if (GitHubConnection.removeDevice(context, project.projectId, target) is GitHubConnection.RemoveOutcome.Removed) {
                val name = device.deviceName ?: "a device"
                val who = lost.login ?: "a deleted account"
                post(
                    context,
                    project,
                    "removed $repository ${device.deployKeyId}",
                    "Removed $name for $who",
                    "From ${project.name}: they can't push to $repository any more.",
                )
            }
        }
    }

    private fun notifyRequest(context: Context, project: HolderProject, issue: DeviceRequestIssue): Boolean {
        val device = issue.request?.deviceName ?: "a device"
        return post(context, project, "${issue.repository}#${issue.number}", "${issue.authorLogin} asks to add $device", "To ${project.name}. Add or decline it in Contributors.")
    }

    private fun notifyAdded(context: Context, project: HolderProject, issue: DeviceRequestIssue) {
        val device = issue.request?.deviceName ?: "a device"
        post(context, project, "${issue.repository}#${issue.number}", "Added $device for ${issue.authorLogin}", "To ${project.name}, as automatic approval is on.")
    }

    /** Shows the notification; false when Holder's notifications are off, so nothing was shown. */
    private fun post(context: Context, project: HolderProject, key: String, title: String, text: String): Boolean {
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return false
        }
        if (!NotificationManagerCompat.from(context).areNotificationsEnabled()) return false
        context.getSystemService(NotificationManager::class.java)?.createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "Device requests", NotificationManager.IMPORTANCE_DEFAULT),
        )
        val id = key.hashCode()
        val intent = Intent(context, MainActivity::class.java).apply {
            action = ACTION_OPEN_PROJECT_CONTRIBUTORS
            putExtra(EXTRA_PROJECT_ID, project.projectId)
            flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP
        }
        val pendingIntent = PendingIntent.getActivity(context, id, intent, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val notification = NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_notification_alert)
            .setContentTitle(title)
            .setContentText(text)
            .setAutoCancel(true)
            .setContentIntent(pendingIntent)
            .build()
        NotificationManagerCompat.from(context).notify(id, notification)
        // A channel the user turned off shows nothing either.
        val channel = context.getSystemService(NotificationManager::class.java)?.getNotificationChannel(CHANNEL_ID)
        return channel == null || channel.importance != NotificationManager.IMPORTANCE_NONE
    }
}
