package team.holder.android.git.github

import android.content.Context
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import team.holder.android.ui.Output

/** What removing someone, or cancelling their invitation, came to. */
sealed interface RemovalOutcome {
    /** GitHub refused, or couldn't be reached: nothing changed. */
    data class NotRemoved(val error: GitHubError) : RemovalOutcome

    /** Asked, but the list couldn't be read again to see it done. */
    data class Unconfirmed(val error: GitHubError) : RemovalOutcome

    /** Asked, but the list still has them. */
    data object StillThere : RemovalOutcome

    /** The invitation had been accepted before it could be cancelled. */
    data object AcceptedFirst : RemovalOutcome

    data object Cancelled : RemovalOutcome

    /** Gone from the list; [devicesRemoved] of their devices' keys deleted and [devicesLeft]
     * not, or [keysError] when the repository's keys couldn't be read. */
    data class Removed(val devicesRemoved: Int, val devicesLeft: Int, val keysError: GitHubError? = null) : RemovalOutcome
}

/** Removes a contributor and, only theirs, their devices' keys, then checks GitHub agrees.
 * It runs to the end even if the page that asked is closed: a removal stopped halfway could
 * leave a device syncing. Anything left over shows on the Contributors page to try again. */
object ContributorRemoval {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    suspend fun remove(context: Context, projectId: String, owner: String, repo: String, contributor: Contributor): RemovalOutcome {
        val app = context.applicationContext
        return scope.async {
            runCatching { removeNow(app, projectId, owner, repo, contributor) }
                .getOrElse { RemovalOutcome.NotRemoved(GitHubError.Unexpected(null, it.message ?: it::class.java.simpleName)) }
        }.await()
    }

    /** Deletes [keys], devices that can still sync; how many couldn't be. */
    suspend fun removeKeys(context: Context, projectId: String, owner: String, repo: String, keys: List<RepositoryKey>): Int {
        val app = context.applicationContext
        return scope.async { deleteKeys(app, projectId, owner, repo, keys) }.await()
    }

    private suspend fun removeNow(context: Context, projectId: String, owner: String, repo: String, contributor: Contributor): RemovalOutcome {
        when (val asked = GitHubConnection.removeContributor(context, owner, repo, contributor)) {
            is GitHubResult.Failure -> return RemovalOutcome.NotRemoved(asked.error)
            is GitHubResult.Success -> Unit
        }
        // A 404 from GitHub proves nothing, so the list says whether it's done.
        val now = when (val read = GitHubConnection.contributors(context, owner, repo)) {
            is GitHubResult.Failure -> return RemovalOutcome.Unconfirmed(read.error)
            is GitHubResult.Success -> read.value
        }
        if (Contributors.stillThere(contributor, now)) return RemovalOutcome.StillThere
        val member = when (contributor) {
            is Contributor.Invited ->
                return if (Contributors.acceptedFirst(contributor, now)) RemovalOutcome.AcceptedFirst else RemovalOutcome.Cancelled
            is Contributor.Member -> contributor
        }
        val keys = when (val listed = GitHubConnection.repositoryKeys(context, owner, repo)) {
            is GitHubResult.Failure -> return RemovalOutcome.Removed(0, 0, listed.error)
            is GitHubResult.Success -> Contributors.keysOf(listed.value, member.id)
        }
        val left = deleteKeys(context, projectId, owner, repo, keys)
        return RemovalOutcome.Removed(devicesRemoved = keys.size - left, devicesLeft = left)
    }

    private suspend fun deleteKeys(context: Context, projectId: String, owner: String, repo: String, keys: List<RepositoryKey>): Int =
        keys.count { key ->
            when (GitHubConnection.removeDevice(context, projectId, GitHubConnection.DeviceKeyTarget(owner, repo, key.id))) {
                // Off GitHub either way, which is what stops the device; a record left behind is tidied later.
                GitHubConnection.RemoveOutcome.Removed, is GitHubConnection.RemoveOutcome.KeyRemovedNotRecorded -> false
                else -> true
            }
        }
}

private fun devices(count: Int): String = if (count == 1) "1 device" else "$count devices"

/** What to tell the owner about removing [contributor]. */
internal fun removalMessage(contributor: Contributor, outcome: RemovalOutcome, describe: (GitHubError) -> String): Output {
    val who = contributor.login
    return when (outcome) {
        is RemovalOutcome.NotRemoved -> Output.needsYou(
            if (contributor is Contributor.Invited) "Couldn't cancel $who's invitation: ${describe(outcome.error)}" else "Couldn't remove $who: ${describe(outcome.error)}",
        )
        is RemovalOutcome.Unconfirmed -> Output.needsYou(
            "Couldn't check with GitHub that $who was removed. Check the list again.",
            describe(outcome.error),
        )
        RemovalOutcome.StillThere -> Output.needsYou(
            if (contributor is Contributor.Invited) "$who's invitation is still open. Try again." else "$who is still a contributor. Try again.",
        )
        RemovalOutcome.AcceptedFirst -> Output.needsYou("$who had already accepted, so they're now a contributor. Remove them if you meant to.")
        RemovalOutcome.Cancelled -> Output.done("Cancelled $who's invitation.")
        is RemovalOutcome.Removed -> when {
            outcome.keysError != null -> Output.needsYou(
                "Removed $who, but couldn't check whether their devices can still sync. Open this page again to check.",
                describe(outcome.keysError),
            )
            outcome.devicesLeft > 0 -> Output.needsYou(
                "Removed $who, but ${devices(outcome.devicesLeft)} of theirs can still sync. Remove ${if (outcome.devicesLeft == 1) "it" else "them"} below.",
            )
            outcome.devicesRemoved > 0 -> Output.done("Removed $who and their ${devices(outcome.devicesRemoved)}.")
            else -> Output.done("Removed $who.")
        }
    }
}
