package team.holder.android.git.github

import android.content.Context
import kotlinx.coroutines.CancellationException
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

    /** Removed as a collaborator, but they can still push through an organization's team, so
     * their devices were left as they are. */
    data object AccessElsewhere : RemovalOutcome

    data object Cancelled : RemovalOutcome

    /** Gone from the list; [devicesRemoved] of their devices' keys deleted and [devicesLeft]
     * not, or [keysError] when the repository's keys couldn't be read. [accountGone] when their
     * GitHub account no longer exists: there was no one to remove, only their devices' keys,
     * which belong to the repository and so outlive the account. */
    data class Removed(
        val devicesRemoved: Int,
        val devicesLeft: Int,
        val keysError: GitHubError? = null,
        val accountGone: Boolean = false,
    ) : RemovalOutcome
}

/** Removes a contributor and, only theirs, their devices' keys, then checks GitHub agrees.
 * It runs to the end even if the page that asked is closed: a removal stopped halfway could
 * leave a device syncing. Anything left over shows on the Contributors page to try again. */
object ContributorRemoval {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    suspend fun remove(context: Context, projectId: String, owner: String, repo: String, contributor: Contributor): RemovalOutcome {
        val steps = GitHubSteps(context.applicationContext, projectId, owner, repo)
        return scope.async { removeNow(steps, contributor) }.await()
    }

    /** Removes [key], a device listed as able to still sync, once GitHub says again, right
     * now, that its account can't push: access may have been given back since the list was
     * read. Never throws. */
    suspend fun removeLeftover(context: Context, projectId: String, owner: String, repo: String, key: RepositoryKey): LeftoverRemoval {
        val steps = GitHubSteps(context.applicationContext, projectId, owner, repo)
        return scope.async { removeLeftoverNow(steps, key) }.await()
    }

    internal suspend fun removeLeftoverNow(steps: Steps, key: RepositoryKey): LeftoverRemoval {
        val userId = key.userId ?: return LeftoverRemoval.Kept(null)
        when (val access = guarded { steps.access(userId) }.getOrElse { GitHubConnection.DeviceAccess.Unknown(unexpected(it)) }) {
            is GitHubConnection.DeviceAccess.Lost -> Unit
            is GitHubConnection.DeviceAccess.Kept -> return LeftoverRemoval.Kept(access.login)
            is GitHubConnection.DeviceAccess.Unknown -> return LeftoverRemoval.Unchecked(access.error)
            else -> return LeftoverRemoval.Kept(null)
        }
        return if (deleteKeys(steps, listOf(key)) == 0) LeftoverRemoval.Removed else LeftoverRemoval.Failed
    }

    /** The keys Holder added for accounts that GitHub says can't push to the repository any more,
     * so those devices can still sync though their person can't. Anyone GitHub can't answer for
     * is left off: only what's known to be lost is offered for removal. */
    suspend fun devicesStillSyncing(context: Context, owner: String, repo: String, contributors: List<Contributor>): GitHubResult<List<RepositoryKey>> {
        val steps = GitHubSteps(context.applicationContext, projectId = "", owner, repo)
        val candidates = when (val keys = steps.keys()) {
            is GitHubResult.Failure -> return keys
            is GitHubResult.Success -> Contributors.leftoverKeys(keys.value, contributors)
        }
        val access = candidates.mapNotNull { it.userId }.distinct().associateWith { userId ->
            guarded { steps.access(userId) }.getOrElse { GitHubConnection.DeviceAccess.Unknown(unexpected(it)) }
        }
        return GitHubResult.Success(Contributors.accessLost(candidates, access))
    }

    /** What a removal asks of GitHub, one repository's worth; a test stands in its own. */
    internal interface Steps {
        suspend fun ask(contributor: Contributor): GitHubResult<Unit>
        suspend fun currentLogin(userId: Long): GitHubResult<String?>
        suspend fun contributors(): GitHubResult<List<Contributor>>
        suspend fun access(userId: Long): GitHubConnection.DeviceAccess
        suspend fun keys(): GitHubResult<List<RepositoryKey>>
        suspend fun removeKey(keyId: Long): GitHubConnection.RemoveOutcome
    }

    private class GitHubSteps(val context: Context, val projectId: String, val owner: String, val repo: String) : Steps {
        override suspend fun ask(contributor: Contributor) = GitHubConnection.removeContributor(context, owner, repo, contributor)
        override suspend fun currentLogin(userId: Long) = GitHubConnection.currentLogin(context, userId)
        override suspend fun contributors() = GitHubConnection.contributors(context, owner, repo)
        override suspend fun access(userId: Long) = GitHubConnection.accountAccess(context, owner, repo, userId)
        override suspend fun keys() = GitHubConnection.repositoryKeys(context, owner, repo)
        override suspend fun removeKey(keyId: Long) =
            GitHubConnection.removeDevice(context, projectId, GitHubConnection.DeviceKeyTarget(owner, repo, keyId))
    }

    internal suspend fun removeNow(steps: Steps, contributor: Contributor): RemovalOutcome {
        // GitHub removes by login, which its owner can change and someone else then take: the
        // login now, from the account's ID, is the one that's still theirs.
        val target = when (contributor) {
            is Contributor.Invited -> contributor
            is Contributor.Member -> when (val found = guarded { steps.currentLogin(contributor.id) }.getOrElse { GitHubResult.Failure(unexpected(it)) }) {
                is GitHubResult.Failure -> return RemovalOutcome.NotRemoved(found.error)
                is GitHubResult.Success -> contributor.copy(
                    login = found.value ?: return guarded { removeDevicesOf(steps, contributor, accountGone = true) }
                        .getOrElse { RemovalOutcome.Removed(0, 0, unexpected(it), accountGone = true) },
                )
            }
        }
        val asked = guarded { steps.ask(target) }.getOrElse { return RemovalOutcome.NotRemoved(unexpected(it)) }
        if (asked is GitHubResult.Failure) return RemovalOutcome.NotRemoved(asked.error)
        // A 404 from GitHub proves nothing, so the list says whether it's done.
        val now = when (val read = guarded { steps.contributors() }.getOrElse { GitHubResult.Failure(unexpected(it)) }) {
            is GitHubResult.Failure -> return RemovalOutcome.Unconfirmed(read.error)
            is GitHubResult.Success -> read.value
        }
        if (Contributors.stillThere(contributor, now)) return RemovalOutcome.StillThere
        val member = when (contributor) {
            is Contributor.Invited ->
                return if (Contributors.acceptedFirst(contributor, now)) RemovalOutcome.AcceptedFirst else RemovalOutcome.Cancelled
            is Contributor.Member -> contributor
        }
        // Removed: whatever happens to their devices from here, that much is done.
        return guarded { removeDevicesOf(steps, member) }.getOrElse { RemovalOutcome.Removed(0, 0, unexpected(it)) }
    }

    /** Deletes [member]'s devices' keys. [accountGone] when GitHub has no such account, which
     * can't push, so there's no access to check. */
    private suspend fun removeDevicesOf(steps: Steps, member: Contributor.Member, accountGone: Boolean = false): RemovalOutcome {
        if (!accountGone) {
            // Someone who can still push, through an organization's team, keeps their devices.
            when (val access = steps.access(member.id)) {
                is GitHubConnection.DeviceAccess.Kept -> return RemovalOutcome.AccessElsewhere
                is GitHubConnection.DeviceAccess.Unknown -> return RemovalOutcome.Removed(0, 0, access.error)
                else -> Unit
            }
        }
        val keys = when (val listed = steps.keys()) {
            is GitHubResult.Failure -> return RemovalOutcome.Removed(0, 0, listed.error, accountGone)
            is GitHubResult.Success -> Contributors.keysOf(listed.value, member.id)
        }
        val left = deleteKeys(steps, keys)
        return RemovalOutcome.Removed(devicesRemoved = keys.size - left, devicesLeft = left, accountGone = accountGone)
    }

    /** Each key on its own: one that fails, however, counts as left and the rest go ahead. */
    internal suspend fun deleteKeys(steps: Steps, keys: List<RepositoryKey>): Int =
        keys.count { key ->
            val outcome = guarded { steps.removeKey(key.id) }.getOrNull()
            // Off GitHub either way, which is what stops the device; a record left behind is tidied later.
            !(outcome == GitHubConnection.RemoveOutcome.Removed || outcome is GitHubConnection.RemoveOutcome.KeyRemovedNotRecorded)
        }

    /** [block]'s result, or what it threw; cancellation still cancels. */
    private inline fun <T> guarded(block: () -> T): Result<T> =
        try {
            Result.success(block())
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            Result.failure(error)
        }

    private fun unexpected(error: Throwable) = GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName)
}

/** What removing a device listed as able to still sync came to. */
sealed interface LeftoverRemoval {
    data object Removed : LeftoverRemoval

    /** Its account can push again ([login]), so the device stays. */
    data class Kept(val login: String?) : LeftoverRemoval

    /** GitHub couldn't say whether its account can push, so the device stays. */
    data class Unchecked(val error: GitHubError) : LeftoverRemoval

    /** Its account can't push, but deleting the key failed. */
    data object Failed : LeftoverRemoval
}

/** What to tell the owner about removing [key]'s device; null when it went. */
internal fun leftoverMessage(key: RepositoryKey, outcome: LeftoverRemoval, describe: (GitHubError) -> String): Output? {
    val name = key.deviceName ?: "the device"
    return when (outcome) {
        LeftoverRemoval.Removed -> null
        is LeftoverRemoval.Kept -> Output.needsYou("${outcome.login ?: "Its owner"} can push to this project again, so $name was kept.")
        is LeftoverRemoval.Unchecked -> Output.needsYou(
            "Couldn't check with GitHub whether $name's owner can still push, so it was kept. Try again.",
            describe(outcome.error),
        )
        LeftoverRemoval.Failed -> Output.needsYou("Couldn't remove $name. Try again.")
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
        RemovalOutcome.AccessElsewhere -> Output.needsYou(
            "Removed $who as a collaborator, but they still have access through an organization, so their devices were left as they are.",
        )
        is RemovalOutcome.Removed -> {
            val lead = if (outcome.accountGone) "$who's GitHub account no longer exists" else "Removed $who"
            when {
                outcome.keysError != null -> Output.needsYou(
                    "$lead, but couldn't check whether their devices can still sync. Open this page again to check.",
                    describe(outcome.keysError),
                )
                outcome.devicesLeft > 0 -> Output.needsYou(
                    "$lead, but ${devices(outcome.devicesLeft)} of theirs can still sync. Remove ${if (outcome.devicesLeft == 1) "it" else "them"} below.",
                )
                outcome.accountGone && outcome.devicesRemoved > 0 -> Output.done("$lead. Removed their ${devices(outcome.devicesRemoved)}.")
                outcome.devicesRemoved > 0 -> Output.done("$lead and their ${devices(outcome.devicesRemoved)}.")
                else -> Output.done("$lead.")
            }
        }
    }
}
