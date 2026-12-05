package team.holder.android.git

import team.holder.android.HolderProject
import team.holder.android.git.github.parseGitHubOwnerRepo

/** What this device can do with an opened [DeviceKeyRequest]. */
sealed interface DeviceKeyApproval {
    /** [project] syncs with the request's GitHub repository, so its owner can add the key here. */
    data class Add(val project: HolderProject, val owner: String, val repo: String) : DeviceKeyApproval

    /** The request names no repository: the device's remote isn't on GitHub, or wasn't set. The
     * key has to be added on the Git host by hand. */
    data object NoRepository : DeviceKeyApproval

    /** No project on this device syncs with the request's [repository]. */
    data class NotHere(val repository: String) : DeviceKeyApproval

    companion object {
        fun forRequest(request: DeviceKeyRequest, projects: List<HolderProject>): DeviceKeyApproval {
            val repository = request.repository ?: return NoRepository
            for (project in projects) {
                val (owner, repo) = project.gitRemoteUrl?.let(::parseGitHubOwnerRepo) ?: continue
                if ("$owner/$repo".equals(repository, ignoreCase = true)) return Add(project, owner, repo)
            }
            return NotHere(repository)
        }
    }
}
