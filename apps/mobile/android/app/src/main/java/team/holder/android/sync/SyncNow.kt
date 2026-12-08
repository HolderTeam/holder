package team.holder.android.sync

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.network.LocalNetworkAccess
import team.holder.android.ui.LocalNetworkPermission

/** Pull to refresh: syncs each of [projects] that has a remote now, one at a time, whatever the
 * background sync setting, since the person asked. A remote on the local network needs Android's
 * permission first, asked for as Sync now does; a project still blocked is skipped, and its
 * reason returned for the person. A project whose sync fails shows it in its sync status. */
suspend fun syncNow(projects: List<HolderProject>, localNetwork: LocalNetworkPermission): String? {
    var blocked: String? = null
    for (project in projects) {
        val remote = project.gitRemoteUrl?.takeIf { it.isNotBlank() } ?: continue
        // Asked at most once: after a no, the rest of this refresh's local remotes are skipped.
        val reason = localNetwork.ensureAllowed(LocalNetworkAccess.hostOfGitRemote(remote), ask = blocked == null)
        if (reason != null) {
            blocked = reason
            continue
        }
        withContext(Dispatchers.IO) {
            runCatching { HolderNative.gitSyncNow(project.projectId) }
            HolderNative.notifyProjectDataChanged(project.projectId)
        }
    }
    return blocked
}
