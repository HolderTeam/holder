package team.holder.android.git.github

import org.json.JSONArray

/** Someone who can work on a repository, or has been invited to. */
sealed interface Contributor {
    val login: String

    /** A collaborator, by their account's [id], which never changes; [owner] for the
     * repository's owner, who can't be removed. */
    data class Member(override val login: String, val owner: Boolean, val id: Long) : Contributor

    /** Invited and not yet accepted; [invitationId] cancels it. */
    data class Invited(override val login: String, val invitationId: Long) : Contributor
}

/** A deploy key on the repository, as GitHub lists it. */
data class RepositoryKey(val id: Long, val title: String) {
    /** The account Holder added it for, from its title; null for a key added by hand. */
    val userId: Long? get() = GitHubNames.keyTitleUserId(title)

    /** That account's login when the key was added, from its title. */
    val login: String? get() = if (userId == null) null else KEY_TITLE_END.find(title)?.groupValues?.get(1)

    /** The device's name, from its title: what's between the repository and the account. */
    val deviceName: String?
        get() {
            if (userId == null) return null
            val base = title.substring(0, KEY_TITLE_END.find(title)?.range?.first ?: return null).trimEnd()
            return base.split(" — ").drop(2).joinToString(" — ").takeIf(String::isNotBlank)
        }

    private companion object {
        val KEY_TITLE_END = Regex("""\(([A-Za-z0-9-]+), #[0-9]+\)$""")
    }
}

internal object Contributors {
    /** `GET /repos/{owner}/{repo}/collaborators`, the owner first, then by name. */
    fun parseCollaborators(json: String, owner: String): List<Contributor.Member> {
        val array = JSONArray(json)
        return (0 until array.length())
            .mapNotNull { index ->
                val user = array.optJSONObject(index) ?: return@mapNotNull null
                val login = user.optString("login").takeIf(String::isNotBlank) ?: return@mapNotNull null
                val id = user.optLong("id", 0L).takeIf { it > 0 } ?: return@mapNotNull null
                Contributor.Member(login, owner = login.equals(owner, ignoreCase = true), id = id)
            }
            .sortedWith(compareBy({ !it.owner }, { it.login.lowercase() }))
    }

    /** `GET /repos/{owner}/{repo}/invitations`: who's been invited, by name. */
    fun parseInvitations(json: String): List<Contributor.Invited> {
        val array = JSONArray(json)
        return (0 until array.length()).mapNotNull { index ->
            val invitation = array.optJSONObject(index) ?: return@mapNotNull null
            val login = invitation.optJSONObject("invitee")?.optString("login")?.takeIf(String::isNotBlank) ?: return@mapNotNull null
            val id = invitation.optLong("id", 0L).takeIf { it > 0 } ?: return@mapNotNull null
            Contributor.Invited(login, id)
        }.sortedBy { it.login.lowercase() }
    }

    /** `GET /user/repository_invitations`, one page. */
    fun parseMyInvitations(json: String): List<MyInvitation> {
        val array = JSONArray(json)
        return (0 until array.length()).mapNotNull { index ->
            val invitation = array.optJSONObject(index) ?: return@mapNotNull null
            val repository = invitation.optJSONObject("repository")?.optString("full_name")?.takeIf(String::isNotBlank) ?: return@mapNotNull null
            val id = invitation.optLong("id", 0L).takeIf { it > 0 } ?: return@mapNotNull null
            MyInvitation(repository, id, invitation.optBoolean("expired"))
        }
    }

    /** `GET /repos/{owner}/{repo}/keys`, one page. */
    fun parseKeys(json: String): List<RepositoryKey> {
        val array = JSONArray(json)
        return (0 until array.length()).mapNotNull { index ->
            val key = array.optJSONObject(index) ?: return@mapNotNull null
            val id = key.optLong("id", 0L).takeIf { it > 0 } ?: return@mapNotNull null
            RepositoryKey(id, key.optString("title"))
        }
    }

    /** The keys Holder added for the account [userId]: what removing that person takes away. */
    fun keysOf(keys: List<RepositoryKey>, userId: Long): List<RepositoryKey> = keys.filter { it.userId == userId }

    /** The keys Holder added for someone not among [contributors]' direct collaborators: only
     * candidates, since an organization's team can give access too. Keys added by hand aren't
     * Holder's to judge. */
    fun leftoverKeys(keys: List<RepositoryKey>, contributors: List<Contributor>): List<RepositoryKey> {
        val members = contributors.filterIsInstance<Contributor.Member>().map { it.id }.toSet()
        return keys.filter { key -> key.userId?.let { it !in members } == true }
    }

    /** Of [candidates], the keys whose account GitHub says can't push any more, by [access]
     * for each account; any it couldn't answer for stay off. */
    fun accessLost(candidates: List<RepositoryKey>, access: Map<Long, GitHubConnection.DeviceAccess>): List<RepositoryKey> =
        candidates.filter { key -> key.userId?.let(access::get) is GitHubConnection.DeviceAccess.Lost }

    /** Whether [contributor] is still on [now], the list read again after removing them. */
    fun stillThere(contributor: Contributor, now: List<Contributor>): Boolean = when (contributor) {
        is Contributor.Member -> now.any { it is Contributor.Member && it.id == contributor.id }
        is Contributor.Invited -> now.any { it is Contributor.Invited && it.invitationId == contributor.invitationId }
    }

    /** Whether the person [invitation] was for has accepted it, so cancelling came too late. */
    fun acceptedFirst(invitation: Contributor.Invited, now: List<Contributor>): Boolean =
        now.any { it is Contributor.Member && it.login.equals(invitation.login, ignoreCase = true) }
}
