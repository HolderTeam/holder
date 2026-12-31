package team.holder.android.ui.screens

import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import team.holder.android.GitSyncStatus
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo

/** What kind of failure a sync error message is, for telling the user what it means and what
 * (if anything) to do. Core passes pull failures through as libgit2's own text, so this reads
 * the text, with the same patterns as core's classify_push_error (GitRepo.cpp) plus the wording
 * Android's resolver and sockets use when there's no network. Checked in core's order: a
 * rejected key mentions "denied" even when it also mentions the host. */
enum class SyncErrorKind {
    /** No network, or the host can't be reached: nothing for the user to fix. */
    OFFLINE,

    /** GitHub (or another remote) refused the sign-in or this device's key. */
    AUTH,

    /** The repository isn't there, or whoever is syncing can't see it. */
    NOT_FOUND,

    /** This phone has no key for the Git server: the person says whether to trust it. */
    SERVER_UNKNOWN,

    /** The Git server has a different key from the one this phone knows. */
    SERVER_CHANGED,

    OTHER,
}

private val AUTH_TEXT = listOf("authentication", "permission denied", "publickey", "access denied")
private val NOT_FOUND_TEXT = listOf("repository not found", "not found")
private val OFFLINE_TEXT = listOf(
    "could not resolve host",
    "failed to resolve address",
    "no address associated",
    "network is unreachable",
    "connection refused",
    "connection reset",
    "failed to connect",
    "software caused connection abort",
    "timed out",
    "timeout",
)

fun syncErrorKind(message: String): SyncErrorKind {
    val text = message.lowercase()
    return when {
        // Core's own words, from RemoteGit.cpp.
        "nobody has said to trust its key" in text -> SyncErrorKind.SERVER_UNKNOWN
        "has a different key from the one this device knows" in text -> SyncErrorKind.SERVER_CHANGED
        AUTH_TEXT.any { it in text } -> SyncErrorKind.AUTH
        NOT_FOUND_TEXT.any { it in text } -> SyncErrorKind.NOT_FOUND
        OFFLINE_TEXT.any { it in text } -> SyncErrorKind.OFFLINE
        else -> SyncErrorKind.OTHER
    }
}

/** One plain sentence for [kind]; the raw message is shown separately, as detail. Offline, it
 * promises a sync on reconnecting only when [backgroundSync] will make one. */
fun syncErrorSummary(kind: SyncErrorKind, backgroundSync: Boolean = true, onGitHub: Boolean = true): String = when (kind) {
    SyncErrorKind.OFFLINE -> if (backgroundSync) {
        "No connection. Holder will sync when this phone is back online."
    } else {
        "No connection. Tap Sync now when this phone is back online."
    }
    SyncErrorKind.AUTH -> if (onGitHub) "GitHub refused to sync this project." else "The Git server didn't accept this device's key."
    SyncErrorKind.NOT_FOUND -> "The repository wasn't found, or this device can't see it."
    SyncErrorKind.SERVER_UNKNOWN -> "This phone hasn't connected to this project's Git server before. Check the server to start syncing."
    SyncErrorKind.SERVER_CHANGED -> "This project's Git server has a different key from the one this phone knows, so Holder stopped syncing with it."
    SyncErrorKind.OTHER -> "Sync didn't finish."
}

/** Why a project just opened from its file has no cards yet, and what to do about it. [error] is
 * the failed pull's own text: when nothing plainer is known, it's shown, as trying again may not
 * help. */
fun cardsNotFetchedText(error: String?): String = when (error?.let(::syncErrorKind)) {
    SyncErrorKind.OFFLINE -> "The project is open to you, but this phone couldn't connect to fetch its cards. Try again when it's back online."
    SyncErrorKind.AUTH, SyncErrorKind.NOT_FOUND ->
        "The project is open to you, but GitHub didn't let Holder fetch its cards. Access that was just given can take a moment. Try again shortly."
    SyncErrorKind.SERVER_UNKNOWN, SyncErrorKind.SERVER_CHANGED ->
        "The project is open to you, but this phone doesn't know its Git server. Open Project Sync to check the server."
    SyncErrorKind.OTHER, null ->
        "The project is open to you, but its cards couldn't be fetched." +
            (error?.let { " Holder was told: ${it.replace(Regex("""^git_\w+ failed \(rc=-?\d+\): """), "")}." } ?: "")
}

/** Whether a project's cards are still only on its Git server: opened here from its file, and
 * never fetched. It isn't an empty project, however empty it looks. */
fun cardsNotHereYet(status: GitSyncStatus?): Boolean =
    status != null && status.lastPullAt == null && status.lastPullStatus == "failed"

/** Whether the person has to say if the Git server is the right one. */
val SyncErrorKind.isAboutServer: Boolean
    get() = this == SyncErrorKind.SERVER_UNKNOWN || this == SyncErrorKind.SERVER_CHANGED

/** Whether the remote refused, or can't be seen: signing in, or being let in again, is what helps.
 * Never when the phone is offline. */
val SyncErrorKind.isRefusal: Boolean
    get() = this == SyncErrorKind.AUTH || this == SyncErrorKind.NOT_FOUND

/** Whether the person's own Git server refused this phone's key, so they have to add it there. */
fun needsKeyOnServer(remote: String?, kind: SyncErrorKind?): Boolean =
    kind == SyncErrorKind.AUTH && !remote.isNullOrBlank() && parseGitHubOwnerRepo(remote) == null &&
        !remote.trim().startsWith("http", ignoreCase = true)

/** Whether a device that has synced with someone else's repository can no longer see it: its
 * owner removed this account, or deleted the repository. [access] is this account's, as GitHub reports it. */
fun lostAccessToRepository(access: RepositoryAccess?, status: GitSyncStatus): Boolean {
    val kind = status.lastSyncError?.let(::syncErrorKind) ?: return false
    return access == RepositoryAccess.NotVisible && kind.isRefusal &&
        (status.lastPushAt != null || status.lastPullAt != null)
}

/** The line Sync now leaves on the Sync screen: what happened. Why it failed is the screen's
 * last-error line just above ([syncErrorSummary]), so it isn't repeated here. A pull that fails
 * skips the push. */
fun syncNowOutcome(
    pullAttempted: Boolean,
    pullError: String?,
    pushAttempted: Boolean,
    pushError: String?,
    conflictsSuffix: String,
): String = when {
    pullAttempted && pullError != null -> "Couldn't sync."
    pushAttempted && pushError != null -> "Brought in changes$conflictsSuffix, but couldn't send this phone's."
    !pullAttempted && !pushAttempted -> "Nothing to sync."
    else -> "Synced$conflictsSuffix."
}

/** The Sync page's one line of status, and whether it needs the person. */
data class SyncStatusLine(val text: String, val needsYou: Boolean)

/** What the Sync page says about [status] at [nowSeconds]: a problem in plain words, or how
 * current the project is. The raw statuses are for "Show sync details". */
fun syncStatusLine(
    status: GitSyncStatus,
    nowSeconds: Long,
    backgroundSync: Boolean = true,
    onGitHub: Boolean = true,
    zone: ZoneId = ZoneId.systemDefault(),
): SyncStatusLine {
    status.lastSyncError?.let { return SyncStatusLine(syncErrorSummary(syncErrorKind(it), backgroundSync, onGitHub), needsYou = true) }
    val last = listOfNotNull(status.lastPushAt, status.lastPullAt).maxOrNull()
    val waiting = status.uncommittedChangesCount + status.unpushedCommitsCount > 0
    val text = when {
        last == null -> "Not synced yet"
        waiting -> "Changes waiting to sync · last synced ${timeAgo(last, nowSeconds, zone)}"
        else -> "Up to date · synced ${timeAgo(last, nowSeconds, zone)}"
    }
    return SyncStatusLine(text, needsYou = false)
}

/** A project's row in the project list: how many cards, when one last changed, and how its
 * sync stands. [edited] holds the first two, null until they're known. [sync] is null
 * until its status is read; [syncNeedsYou] when that part
 * is a problem for the person to look at. */
data class ProjectActivity(val edited: String?, val sync: String?, val syncNeedsYou: Boolean) {
    /** The line as plain text, its parts joined; empty while nothing is known. */
    val text: String get() = listOfNotNull(edited, sync).joinToString(" · ")
}

/** What the project list says under a project's name, in the Sync page's words, short enough
 * for one line on a phone. [cardCount] is null until the project's activity is read, and then
 * nothing is said about its cards: never "No cards yet" for one not yet counted. An offline
 * failure isn't the person's to fix, so it reads as waiting, not as a problem. [onlyHere] is a
 * project no server has a copy of: said quietly, as keeping one here only is fine. */
fun projectActivity(
    cardCount: Int?,
    lastCardChangeAt: Long?,
    status: GitSyncStatus?,
    nowSeconds: Long,
    zone: ZoneId = ZoneId.systemDefault(),
    onlyHere: Boolean = false,
): ProjectActivity {
    fun ago(at: Long) = timeAgo(at, nowSeconds, zone, short = true)
    val edited = when {
        cardCount == null -> null
        cardCount == 0 && lastCardChangeAt == null -> if (cardsNotHereYet(status)) "Cards not here yet" else "No cards yet"
        // A project whose cards are all in the trash has none, but was edited.
        else -> listOfNotNull(
            if (cardCount == 0) "No cards" else if (cardCount == 1) "1 card" else "$cardCount cards",
            lastCardChangeAt?.let { "Edited ${ago(it)}" },
        ).joinToString(" · ")
    }
    if (onlyHere) return ProjectActivity(edited, "Only on this device", syncNeedsYou = false)
    if (status == null) return ProjectActivity(edited, null, syncNeedsYou = false)
    val last = listOfNotNull(status.lastPushAt, status.lastPullAt).maxOrNull()
    val waiting = status.uncommittedChangesCount + status.unpushedCommitsCount > 0
    val error = status.lastSyncError
    return when {
        error != null && syncErrorKind(error) == SyncErrorKind.OFFLINE -> ProjectActivity(edited, "Offline", syncNeedsYou = false)
        error != null -> ProjectActivity(edited, "Sync needs you", syncNeedsYou = true)
        last == null -> ProjectActivity(edited, "Not synced yet", syncNeedsYou = false)
        waiting -> ProjectActivity(edited, "Waiting to sync", syncNeedsYou = false)
        else -> ProjectActivity(edited, "Synced ${ago(last)}", syncNeedsYou = false)
    }
}

/** "just now", "5 minutes ago", "3 hours ago", "yesterday", or "on 6 Dec"; [short] says "5 min
 * ago" and "3 hr ago", for a line with little room. */
internal fun timeAgo(epochSeconds: Long, nowSeconds: Long, zone: ZoneId = ZoneId.systemDefault(), short: Boolean = false): String {
    val seconds = (nowSeconds - epochSeconds).coerceAtLeast(0)
    fun count(n: Long, unit: String) = when {
        short && unit == "minute" -> "$n min ago"
        short && unit == "hour" -> "$n hr ago"
        else -> "$n $unit${if (n == 1L) "" else "s"} ago"
    }
    val then = Instant.ofEpochSecond(epochSeconds).atZone(zone).toLocalDate()
    val today = Instant.ofEpochSecond(nowSeconds).atZone(zone).toLocalDate()
    return when {
        seconds < 60 -> "just now"
        seconds < 3_600 -> count(seconds / 60, "minute")
        then == today -> count(seconds / 3_600, "hour")
        then == today.minusDays(1) -> "yesterday"
        else -> "on " + DateTimeFormatter.ofPattern("d MMM").withZone(zone).format(Instant.ofEpochSecond(epochSeconds))
    }
}
