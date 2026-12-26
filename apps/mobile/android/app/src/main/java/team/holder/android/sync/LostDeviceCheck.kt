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
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo

/** Opens a project's Contributors page, where its devices are; the project's ID is in
 * [EXTRA_PROJECT_ID]. The action's name is from when they were on the Sync page: kept, so a
 * notification already shown still opens. */
const val ACTION_OPEN_PROJECT_CONTRIBUTORS = "team.holder.android.action.OPEN_PROJECT_SYNC"
const val EXTRA_PROJECT_ID = "team.holder.android.extra.PROJECT_ID"

private const val CHECK_INTERVAL_MS = 5 * 60_000L
private const val CHANNEL_ID = "device_requests"
private const val LAST_CHECK = "last_check"

/** Removes devices an earlier Holder added to a repository by their own key, once GitHub says
 * their person can't push there any more: such a key works whoever has been removed. Run by
 * background sync, on the repositories this account can administer. */
object LostDeviceCheck {
    suspend fun run(context: Context, projects: List<HolderProject>, now: Long = System.currentTimeMillis()) {
        val github = projects.mapNotNull { project -> project.gitRemoteUrl?.let(::parseGitHubOwnerRepo)?.let { project to it } }
            // Most projects have no such device: nothing to ask GitHub about.
            .filter { (project, _) -> runCatching { HolderNative.listProjectDevices(project.projectId) }.getOrNull().orEmpty().isNotEmpty() }
        if (github.isEmpty() || !takeCheck(context, now)) return
        if (GitHubConnection.status(context) !is GitHubStatus.Connected) return
        for ((project, ownerRepo) in github) {
            val (owner, repo) = ownerRepo
            val access = (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value
            if (access == RepositoryAccess.Admin) removeLostDevices(context, project, "$owner/$repo")
        }
    }

    /** Whether it's time for a check; if so, records [now] as the last one. */
    private fun takeCheck(context: Context, now: Long): Boolean {
        val prefs = context.getSharedPreferences("device_requests", Context.MODE_PRIVATE)
        if (!isDue(now, prefs.getLong(LAST_CHECK, 0), CHECK_INTERVAL_MS)) return false
        prefs.edit().putLong(LAST_CHECK, now).apply()
        return true
    }

    /** Due once [intervalMs] has passed, or when the clock went back. */
    internal fun isDue(now: Long, last: Long, intervalMs: Long): Boolean = now - last !in 0 until intervalMs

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

    /** Shows the notification, unless Holder's are off. */
    private fun post(context: Context, project: HolderProject, key: String, title: String, text: String) {
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        if (!NotificationManagerCompat.from(context).areNotificationsEnabled()) return
        context.getSystemService(NotificationManager::class.java)?.createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "Removed devices", NotificationManager.IMPORTANCE_DEFAULT),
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
    }
}
