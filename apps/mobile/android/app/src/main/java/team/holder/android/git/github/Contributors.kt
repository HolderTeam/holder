package team.holder.android.git.github

import org.json.JSONArray

/** Someone who can work on a repository, or has been invited to. */
sealed interface Contributor {
    val login: String

    /** A collaborator; [owner] for the repository's owner, who can't be removed. */
    data class Member(override val login: String, val owner: Boolean) : Contributor

    /** Invited and not yet accepted; [invitationId] cancels it. */
    data class Invited(override val login: String, val invitationId: Long) : Contributor
}

internal object Contributors {
    /** `GET /repos/{owner}/{repo}/collaborators`, the owner first, then by name. */
    fun parseCollaborators(json: String, owner: String): List<Contributor.Member> {
        val array = JSONArray(json)
        return (0 until array.length())
            .mapNotNull { array.optJSONObject(it)?.optString("login")?.takeIf(String::isNotBlank) }
            .map { Contributor.Member(it, owner = it.equals(owner, ignoreCase = true)) }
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
}
