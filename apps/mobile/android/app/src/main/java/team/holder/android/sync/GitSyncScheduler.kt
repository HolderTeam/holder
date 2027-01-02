package team.holder.android.sync

import android.content.Context
import android.util.Log
import androidx.work.Constraints
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.workDataOf
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import team.holder.android.HolderNative
import team.holder.android.HolderSettings
import team.holder.android.network.LocalNetworkAccess

private const val UNIQUE_WORK_NAME = "git-sync"
private const val SOON_WORK_NAME = "git-sync-soon"
private const val OPEN_WORK_NAME = "git-sync-open"
internal const val SHOWN_WORK_NAME = "git-sync-shown"

/** Input to [GitSyncWorker]: sync now, not when the user's interval says it's due. */
internal const val SYNC_SOON_KEY = "soon"

/** Input to [GitSyncWorker]: the only project to sync. */
internal const val SYNC_PROJECT_KEY = "project"

/** How long after the last change a sync starts: typing a card makes one sync, not one per
 * autosave. */
internal const val SYNC_AFTER_CHANGE_SECONDS = 30L

/** The project on screen doesn't wait for that, so that what was written is soon on the
 * person's other devices. */
internal const val SEND_SHOWN_AFTER_CHANGE_SECONDS = 5L

/** Opening Holder syncs at most this often, so returning to it again and again doesn't. While
 * it stays open, it pulls this often too, so another device's changes arrive within a minute. */
internal const val SYNC_ON_OPEN_MIN_GAP_MS = 60_000L

/** How often the project on screen is pulled, so that people using it together see each other's
 * changes soon. */
internal const val PULL_SHOWN_PROJECT_MS = 15_000L

/** Reconciles WorkManager's scheduled periodic sync with HolderSettings, matching an
 * enable/disable toggle and an interval the user can change from SettingsScreen. Call
 * whenever either setting changes, and once at app startup to restore the schedule (a fresh
 * process doesn't automatically know a periodic work request was enqueued in a past one). */
object GitSyncScheduler {
    fun reconcile(context: Context, enabled: Boolean, intervalMinutes: Int) {
        val workManager = WorkManager.getInstance(context)
        if (!enabled) {
            workManager.cancelUniqueWork(UNIQUE_WORK_NAME)
            return
        }

        val request = PeriodicWorkRequestBuilder<GitSyncWorker>(intervalMinutes.toLong(), TimeUnit.MINUTES)
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
            .build()
        workManager.enqueueUniquePeriodicWork(UNIQUE_WORK_NAME, ExistingPeriodicWorkPolicy.UPDATE, request)
    }

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private var pending: Job? = null
    private var lastOpenSyncAt = 0L
    private var whileOpen: Job? = null

    /** The project whose screens are showing, if any. */
    @Volatile
    var shownProjectId: String? = null

    /** Syncs [SYNC_AFTER_CHANGE_SECONDS] after the last of a run of local changes, and the
     * project on screen after [SEND_SHOWN_AFTER_CHANGE_SECONDS]. Each change restarts the wait.
     * The sync waits for a network, so changes made offline go out once the phone is back
     * online. GitSyncWorker skips it when background sync is off. */
    @Synchronized
    fun syncAfterChange(context: Context) {
        val appContext = context.applicationContext
        pending?.cancel()
        pending = scope.launch {
            delay(SEND_SHOWN_AFTER_CHANGE_SECONDS * 1000)
            shownProjectId?.let { enqueueShown(appContext, it) }
            delay((SYNC_AFTER_CHANGE_SECONDS - SEND_SHOWN_AFTER_CHANGE_SECONDS) * 1000)
            enqueueSoon(appContext)
        }
    }

    /** Syncs when Holder is opened, to bring in what other devices changed; at most once a
     * minute. */
    @Synchronized
    fun syncOnOpen(context: Context, nowMs: Long = System.currentTimeMillis()) {
        if (nowMs - lastOpenSyncAt < SYNC_ON_OPEN_MIN_GAP_MS) return
        lastOpenSyncAt = nowMs
        enqueueOpenSync(context.applicationContext)
    }

    /** A pull while Holder is open, in its own queue of at most one: while one waits for a
     * network or runs, a newer one is dropped, so being offline doesn't pile them up behind the
     * syncs that send changes. */
    private fun enqueueOpenSync(context: Context) {
        val request = OneTimeWorkRequestBuilder<GitSyncWorker>()
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
            .setInputData(workDataOf(SYNC_SOON_KEY to true))
            .build()
        WorkManager.getInstance(context).enqueueUniqueWork(OPEN_WORK_NAME, ExistingWorkPolicy.KEEP, request)
    }

    /** Holder came to the foreground: sync now if it hasn't lately, then about once a minute
     * while it stays open, and the project on screen more often. A sync with nothing new is one
     * small request per project. */
    @Synchronized
    fun foregroundStarted(context: Context) {
        val appContext = context.applicationContext
        syncOnOpen(appContext)
        // Already counting, as after a rotation: carry on, so the minute isn't started over.
        if (whileOpen?.isActive == true) return
        whileOpen = scope.launch {
            var sinceSync = 0L
            while (true) {
                delay(PULL_SHOWN_PROJECT_MS)
                sinceSync += PULL_SHOWN_PROJECT_MS
                if (sinceSync >= SYNC_ON_OPEN_MIN_GAP_MS) {
                    sinceSync = 0
                    syncOnOpen(appContext)
                } else {
                    shownProjectId?.let { pullShown(appContext, it) }
                }
            }
        }
    }

    /** Only the project on screen, and only what others sent: the usual sync sends this phone's
     * changes, and reports problems. */
    private suspend fun pullShown(context: Context, projectId: String) {
        try {
            if (!HolderSettings.gitBackgroundSyncEnabled(context).first()) return
            val remote = HolderNative.getProject(projectId).gitRemoteUrl
            if (remote.isNullOrEmpty()) return
            if (LocalNetworkAccess.isBlocked(context, LocalNetworkAccess.hostOfGitRemote(remote))) return
            HolderNative.gitSyncIfDue(projectId, pushIntervalSeconds = Int.MAX_VALUE, pullIntervalSeconds = 10)
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (e: Exception) {
            Log.w("GitSyncScheduler", "Couldn't pull the project on screen", e)
        }
    }

    /** Holder left the foreground: stop pulling, and send changes still waiting out
     * [SYNC_AFTER_CHANGE_SECONDS] now, before Android pauses the app. */
    @Synchronized
    fun foregroundStopped(context: Context) {
        whileOpen?.cancel()
        whileOpen = null
        if (pending?.isActive == true) {
            pending?.cancel()
            pending = null
            enqueueSoon(context.applicationContext)
        }
    }

    /** One sync of [projectId] as soon as there's a network. Trying without one would fail, and
     * make the project wait before the next try. One is enough, however often somebody pauses
     * meanwhile: it sends whatever is there, and [syncAfterChange] what comes while it runs. */
    internal fun enqueueShown(context: Context, projectId: String) {
        val request = OneTimeWorkRequestBuilder<GitSyncWorker>()
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
            .setInputData(workDataOf(SYNC_SOON_KEY to true, SYNC_PROJECT_KEY to projectId))
            .build()
        WorkManager.getInstance(context).enqueueUniqueWork(SHOWN_WORK_NAME, ExistingWorkPolicy.KEEP, request)
    }

    /** One sync as soon as there's a network. One already running isn't cancelled: this one runs
     * after it, so a change made during that sync is still sent. */
    internal fun enqueueSoon(context: Context) {
        val request = OneTimeWorkRequestBuilder<GitSyncWorker>()
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
            .setInputData(workDataOf(SYNC_SOON_KEY to true))
            .build()
        WorkManager.getInstance(context).enqueueUniqueWork(SOON_WORK_NAME, ExistingWorkPolicy.APPEND_OR_REPLACE, request)
    }
}
