package team.holder.android.sync

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative

/** Pull to refresh: syncs each of [projectIds] that has a remote now, one at a time, whatever the
 * background sync setting, since the person asked. A project that fails shows it in its sync
 * status; the others still sync. */
suspend fun syncNow(projectIds: List<String>) = withContext(Dispatchers.IO) {
    for (projectId in projectIds) {
        runCatching { HolderNative.gitSyncNow(projectId) }
        HolderNative.notifyProjectDataChanged(projectId)
    }
}
