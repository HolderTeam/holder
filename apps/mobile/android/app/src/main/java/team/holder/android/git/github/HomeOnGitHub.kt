package team.holder.android.git.github

import org.json.JSONObject
import java.time.Instant

/** A repository that looks like the person's Home from another device. Only its name says so: it may be an old one that
 * nothing uses any more. */
data class HomeOnGitHub(val name: String, val lastChanged: Instant?)

/** One of the repositories Holder may use, as far as [otherHomeIn] needs it. */
internal data class ListedRepository(val owner: String, val name: String, val pushedAt: Instant?)

/** `GET /user/installations/{id}/repositories`, one page. */
internal fun parseListedRepositories(json: String): List<ListedRepository> {
    val array = JSONObject(json).getJSONArray("repositories")
    return (0 until array.length()).mapNotNull { index ->
        val repository = array.optJSONObject(index) ?: return@mapNotNull null
        val owner = repository.optJSONObject("owner")?.optString("login")?.takeIf(String::isNotBlank) ?: return@mapNotNull null
        val name = repository.optString("name").takeIf(String::isNotBlank) ?: return@mapNotNull null
        ListedRepository(owner, name, runCatching { Instant.parse(repository.optString("pushed_at")) }.getOrNull())
    }
}

/** Holder names Home's repository like this on every device: [GitHubConnection.repoNameFor]. */
private val HOME_REPOSITORY = Regex("holder-home-([0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12})")

/** The Home in [repositories] that changed last and belongs to [login], leaving out this phone's own one, [ownHomeId]. */
internal fun otherHomeIn(repositories: List<ListedRepository>, login: String, ownHomeId: String): HomeOnGitHub? = repositories
    .filter { it.owner.equals(login, ignoreCase = true) }
    .filter { repository -> HOME_REPOSITORY.matchEntire(repository.name)?.let { it.groupValues[1] != ownHomeId } == true }
    .maxByOrNull { it.pushedAt ?: Instant.EPOCH }
    ?.let { HomeOnGitHub(it.name, it.pushedAt) }
