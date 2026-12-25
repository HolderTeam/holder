package team.holder.android.ui.screens

import team.holder.android.git.github.JoinOutcome
import team.holder.android.git.github.RepositoryAccess

/** Why someone couldn't join a shared project, and what to do about it. The words match Desktop's,
 * so the person who shared it finds the same things on either. Null when they did. */
internal fun notJoinedText(login: String?, outcome: JoinOutcome): String? {
    val who = login ?: "This account"
    val them = login ?: "it"
    return when (outcome) {
        JoinOutcome.Joined, JoinOutcome.AlreadyIn, JoinOutcome.ReadOnly -> null
        JoinOutcome.InvitationExpired -> "The invitation has run out. Ask whoever sent you the file to invite $them again."
        JoinOutcome.NotInvited -> "$who hasn't been invited to this project. Ask whoever sent you the file to invite $them. " +
            "If they invited another account, sign in as that one in Settings, under Sync."
    }
}

/** Why GitHub refuses to sync [repository] as the account signed in, and what to do about it;
 * [access] is null when GitHub couldn't be asked. */
internal fun refusedText(repository: String, access: RepositoryAccess?): String {
    val owner = repository.substringBefore('/')
    return when (access) {
        RepositoryAccess.Admin, RepositoryAccess.Write ->
            "Your GitHub account can change $repository, but GitHub still refuses it. Check that Holder is allowed to use the " +
                "repository, or try again in a moment."
        RepositoryAccess.Read -> "Your GitHub account can only read $repository. Ask $owner to invite you."
        RepositoryAccess.NotVisible ->
            "Your GitHub account can't open $repository. Ask $owner to invite you, or sign in as the account they invited in " +
                "Settings, under Sync. What's already on this phone stays here."
        RepositoryAccess.Unknown, null -> "Couldn't check what your GitHub account can do with $repository. Try again."
    }
}
