package team.holder.android

import team.holder.android.contract.Claim
import team.holder.android.contract.ClaimText
import team.holder.android.contract.GitContributor
import team.holder.android.contract.GitContributorState
import team.holder.android.contract.HistoryAttribution
import team.holder.android.contract.HistoryAttributionState
import team.holder.android.contract.Identities

/** Display Core's interpretation without changing the pair used for evidence lookups. */
internal fun HolderCardHistoryEntry.authorCredit(match: HistoryAttribution? = attribution): String {
    val git = when {
        authorName.isNotBlank() -> authorLabel(authorName, authorUsername?.takeIf { it.isNotBlank() })
        !authorUsername.isNullOrBlank() -> "@$authorUsername"
        else -> authorEmail.ifBlank { "Unknown author" }
    }
    return when (match?.state) {
        HistoryAttributionState.RESOLVED -> match.displayName
            ?.takeIf { !match.identityId.isNullOrBlank() && it.isNotBlank() } ?: git
        HistoryAttributionState.AMBIGUOUS -> "Competing claims · $git"
        HistoryAttributionState.MIXED -> "Mixed attribution · $git"
        HistoryAttributionState.UNKNOWN ->
            if (authorEmail.trim().equals("holder@localhost", ignoreCase = true)) "Anonymous" else git
        null -> git
    }
}

/** Only add IDs to the timeline when different people share a visible name. */
internal fun List<HolderCardHistoryEntry>.sharedAuthorNames(): Set<String> = asSequence()
    .filter { it.attribution?.state == HistoryAttributionState.RESOLVED && !it.attribution.identityId.isNullOrBlank() }
    .map { it.authorCredit() to it.attribution?.identityId }
    .distinct()
    .groupingBy { it.first }.eachCount().filterValues { it > 1 }.keys

internal fun HolderCardHistoryEntry.creditWithId(match: HistoryAttribution?): String {
    val label = authorCredit(match)
    return if (match?.state == HistoryAttributionState.RESOLVED && !match.identityId.isNullOrBlank())
        "$label · ${match.identityId.takeLast(8)}" else label
}

internal data class HistoryContributor(
    val identityId: String,
    val displayName: String?,
    val claims: List<Claim>,
    val recent: GitContributor?,
    val partialDirectory: Boolean,
)

// Only fetch evidence on demand. Resolve the exact Git pair at author time, never at commit time.
internal fun historyContributors(
    handle: Long,
    projectId: String,
    entry: HolderCardHistoryEntry,
    save: HolderCardHistorySave,
): List<HistoryContributor> {
    val match = save.attribution ?: return emptyList()
    val resolved = Identities.resolveGitAuthor(handle, projectId, entry.authorName, entry.authorEmail, save.authoredAt)
    if (resolved.state.value != match.state.value || resolved.identityId != match.identityId) return emptyList()
    val claims = resolved.claimIds.map { Identities.getClaim(handle, projectId, it) }
    val pair = "${entry.authorName} <${entry.authorEmail}>"
    val current = claims.all { claim ->
        !claim.withdrawn && claim.property == "git_author" && (claim.value as? ClaimText)?.text == pair
    }
    if (claims.isEmpty() || !current) return emptyList()

    val page = Identities.listGitContributors(handle, projectId)
    return claims.groupBy { it.subject.objectId }.map { (id, supporting) ->
        val recent = page.items.firstOrNull { it.state == GitContributorState.RESOLVED && it.identityId == id }
        // A contested pair or an older commit may have no resolved row in the recent directory.
        val name = if (recent != null) recent.displayName else {
            Identities.getIdentity(handle, projectId, id).preferredNameClaimId?.let {
                val claim = Identities.getClaim(handle, projectId, it)
                if (claim.withdrawn) null else (claim.value as? ClaimText)?.text
            }
        }
        HistoryContributor(id, name, supporting, recent, page.nextCursor != null)
    }
}
