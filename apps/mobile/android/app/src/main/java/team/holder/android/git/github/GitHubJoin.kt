package team.holder.android.git.github

/** What joining a shared project's repository came to. */
enum class JoinOutcome {
    /** The invitation was accepted. */
    Joined,

    /** The account could already push. */
    AlreadyIn,

    /** Not invited, but the account can read the repository, so the cards arrive. */
    ReadOnly,

    /** There's an invitation, but it has run out. */
    InvitationExpired,
    NotInvited,
    ;

    /** Whether the project's cards can be fetched now. */
    val canFetch: Boolean get() = this == Joined || this == AlreadyIn || this == ReadOnly
}

/** Joins a project someone shared: accepts the signed-in account's invitation to its repository,
 * the one named in the project's file or else its own for that repository. */
internal object GitHubJoin {
    /** What joining asks of GitHub, one repository's worth; a test stands in its own. */
    interface Steps {
        suspend fun access(): GitHubResult<RepositoryAccess>
        suspend fun accept(invitationId: Long): GitHubResult<Boolean>
        suspend fun myInvitations(): GitHubResult<List<MyInvitation>>
    }

    suspend fun join(steps: Steps, repository: String, invitationId: Long?): GitHubResult<JoinOutcome> {
        val access = steps.access().orReturn { return it }
        if (access.canPush) return GitHubResult.Success(JoinOutcome.AlreadyIn)
        // Someone who can only read it, such as a public one, may have been invited to do more.
        if (invitationId != null) {
            if (steps.accept(invitationId).orReturn { return it }) return GitHubResult.Success(JoinOutcome.Joined)
            // Accepted meanwhile, on GitHub or on another device.
            if (steps.access().orReturn { return it }.canPush) return GitHubResult.Success(JoinOutcome.AlreadyIn)
        }
        // One that can still be accepted, if there's also an old one.
        val mine = steps.myInvitations().orReturn { return it }
            .filter { it.repository.equals(repository, ignoreCase = true) }
            .minByOrNull { it.expired }
        if (mine != null && !mine.expired) {
            if (steps.accept(mine.id).orReturn { return it }) return GitHubResult.Success(JoinOutcome.Joined)
            val now = steps.access().orReturn { return it }
            return GitHubResult.Success(if (now.canPush) JoinOutcome.AlreadyIn else JoinOutcome.NotInvited)
        }
        return GitHubResult.Success(
            when {
                mine != null -> JoinOutcome.InvitationExpired
                access == RepositoryAccess.Read -> JoinOutcome.ReadOnly
                else -> JoinOutcome.NotInvited
            },
        )
    }

    private inline fun <T> GitHubResult<T>.orReturn(leave: (GitHubResult.Failure) -> Nothing): T = when (this) {
        is GitHubResult.Failure -> leave(this)
        is GitHubResult.Success -> value
    }
}
