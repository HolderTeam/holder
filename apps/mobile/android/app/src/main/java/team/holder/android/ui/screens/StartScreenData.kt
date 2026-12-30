package team.holder.android.ui.screens

import java.time.DayOfWeek
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.TextStyle
import java.time.temporal.ChronoUnit
import java.util.Locale
import team.holder.android.HolderMilestone
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.contract.CardListItem
import team.holder.android.contract.ContractException
import team.holder.android.contract.KeyMissingException
import team.holder.android.contract.KeyringUnavailableException
import team.holder.android.contract.ListCardsOrder

/** How many cards Recent adds at a time as it scrolls, and asks each project for per fetch. */
internal const val START_RECENT_PAGE = 30

/** The most cards a reload (after a sync, or coming back from a card) fetches in one go. Far
 * enough to put someone back where they were in ordinary use, without reading thousands of
 * cards because they had scrolled a long way down. */
internal const val START_RELOAD_MAX = 200

/** How many recent cards a reload fetches, given how many were showing. */
internal fun startReloadCount(shown: Int): Int = shown.coerceIn(START_RECENT_PAGE, START_RELOAD_MAX)

/** How far back an unfinished deadline-like milestone still counts as overdue. */
internal const val START_OVERDUE_DAYS = 7L

/** How far ahead an upcoming milestone counts as imminent (today plus this many days). */
internal const val START_UPCOMING_DAYS = 3L

/** Milestone kinds that are "things to do by a date": only these are shown once their day has
 * passed. Anything else (an appointment, a birthday) simply drops off the strip afterwards. "due"
 * is for a milestone shown by a due date, which with no kind is labelled by that role. */
private val OVERDUE_KINDS = setOf("due", "deadline", "expiry", "renewal", "mot", "service", "exam")

data class StartRecentCard(
    val projectId: String,
    val projectName: String,
    val cardId: String,
    val title: String,
    val snippet: String,
    val updatedAt: Long,
)

data class StartMilestone(
    val projectId: String,
    val projectName: String,
    val cardId: String,
    val cardTitle: String,
    val milestoneId: String,
    val label: String,
    val dueLabel: String,
    val overdue: Boolean,
    val day: LocalDate,
    val startAt: Long,
)

data class StartScreenData(
    val projects: List<HolderProject>,
    val recentCards: List<StartRecentCard>,
    val milestones: List<StartMilestone>,
    /** Where Recent has got to in each project, to carry on from as the list scrolls. */
    val recentSources: List<RecentSource> = emptyList(),
)

/** Recent's progress through one project's cards, most recently edited first. */
data class RecentSource(
    val project: HolderProject,
    /** Fetched but not shown yet, newest first. */
    val pending: List<StartRecentCard> = emptyList(),
    /** Where the next fetch starts: null before the first fetch, and once [exhausted]. */
    val cursor: String? = null,
    val exhausted: Boolean = false,
)

/** True once every project's cards have all been shown. */
internal fun List<RecentSource>.allShown(): Boolean = all { it.exhausted && it.pending.isEmpty() }

internal class RecentPage(val cards: List<StartRecentCard>, val nextCursor: String?)

/**
 * Takes up to [count] more cards, most recently edited first across every project. A card is
 * only taken once every project that could still hold a newer one has its next page fetched, so
 * the order is exact however the projects interleave. Returns the cards and the sources to carry
 * on from.
 */
internal fun takeRecent(
    sources: List<RecentSource>,
    count: Int,
    fetch: (RecentSource) -> RecentPage,
): Pair<List<StartRecentCard>, List<RecentSource>> {
    val state = sources.toMutableList()
    val taken = mutableListOf<StartRecentCard>()
    while (taken.size < count) {
        for (i in state.indices) {
            var source = state[i]
            while (source.pending.isEmpty() && !source.exhausted) {
                val page = fetch(source)
                // An empty page that doesn't move the cursor on would otherwise loop for ever.
                val stuck = page.cards.isEmpty() && page.nextCursor == source.cursor
                source = source.copy(
                    pending = page.cards,
                    cursor = page.nextCursor,
                    exhausted = page.nextCursor == null || stuck,
                )
            }
            state[i] = source
        }
        val newest = state.indices
            .filter { state[it].pending.isNotEmpty() }
            .maxByOrNull { state[it].pending.first().updatedAt }
            ?: break
        taken += state[newest].pending.first()
        state[newest] = state[newest].copy(pending = state[newest].pending.drop(1))
    }
    return taken to state
}

/** The next page of one project's most recently edited cards. Blocking: call from Dispatchers.IO. */
internal fun fetchRecentPage(source: RecentSource): RecentPage {
    val project = source.project
    var nextCursor: String? = null
    fun page(includeContent: Boolean) = HolderNative.listCardsPage(
        project.projectId,
        order = ListCardsOrder.UPDATED_DESC,
        limit = START_RECENT_PAGE,
        cursor = source.cursor,
        includeContent = includeContent,
    ).also { nextCursor = it.nextCursor }.items
    val cards = recentItemsReadingEachBodyOnFailure(
        withContent = { page(includeContent = true) },
        withoutContent = { page(includeContent = false) },
        content = { HolderNative.getCardContent(project.projectId, it.cardId) },
    )
        .filter { it.deletedAt == null }
        .map { card ->
            StartRecentCard(
                projectId = project.projectId,
                projectName = project.name,
                cardId = card.cardId,
                title = card.title,
                snippet = cardSnippet(card.content.orEmpty(), card.title),
                updatedAt = card.updatedAt,
            )
        }
    return RecentPage(cards, nextCursor)
}

/** The projects that [read] doesn't find locked: their key is missing, or in a keyring that can't be
 * used now. Fails, saying which it is, when that is all of them. */
internal fun readableProjects(projects: List<HolderProject>, read: (HolderProject) -> Unit): List<HolderProject> {
    var locked: ContractException? = null
    val readable = projects.filter { project ->
        try {
            read(project)
            true
        } catch (e: KeyMissingException) {
            locked = e
            false
        } catch (e: KeyringUnavailableException) {
            locked = e
            false
        } catch (_: ContractException) {
            // One damaged card doesn't make the project locked.
            true
        }
    }
    if (readable.isEmpty()) locked?.let { throw it }
    return readable
}

/** Loads everything the start screen shows, with the first [recentCount] recent cards. Blocking:
 * call from Dispatchers.IO. */
internal fun loadStartScreenData(
    today: LocalDate = LocalDate.now(),
    zone: ZoneId = ZoneId.systemDefault(),
    recentCount: Int = START_RECENT_PAGE,
): StartScreenData {
    val projects = HolderNative.listProjects()

    // A locked project mustn't keep the others' cards off this screen. Opening it says what's wrong.
    val readable = readableProjects(projects) {
        HolderNative.listCardsPage(it.projectId, limit = 1, includeContent = true)
    }

    val (recentCards, recentSources) = takeRecent(readable.map { RecentSource(it) }, recentCount, ::fetchRecentPage)

    val from = today.minusDays(START_OVERDUE_DAYS).atStartOfDay(zone).toEpochSecond()
    val to = today.plusDays(START_UPCOMING_DAYS).atStartOfDay(zone).toEpochSecond()
    val milestones = readable.flatMap { project ->
        HolderNative.listMilestonesInRange(project.projectId, from, to).map { project to it }
    }
    return StartScreenData(projects, recentCards, attentionMilestones(milestones, today, zone), recentSources)
}

/** A project's recent cards with their bodies, for the previews. A listing with bodies fails
 * as a whole when any one body can't be read (a card file missing, or one that won't decrypt),
 * which would empty Recent. Then list without bodies and read each on its own: an unreadable
 * card keeps its row with no preview. A missing key still fails, so the app can ask for it. */
internal fun recentItemsReadingEachBodyOnFailure(
    withContent: () -> List<CardListItem>,
    withoutContent: () -> List<CardListItem>,
    content: (CardListItem) -> String,
): List<CardListItem> =
    try {
        withContent()
    } catch (e: KeyMissingException) {
        throw e
    } catch (_: ContractException) {
        withoutContent().map { card ->
            val body = try {
                content(card)
            } catch (e: KeyMissingException) {
                throw e
            } catch (_: ContractException) {
                null
            }
            card.copy(content = body)
        }
    }

private val ATX_HEADING = Regex("^#{1,6}[ \t]+")
private val LIST_MARKER = Regex("^([-*+]|\\d+[.)])[ \t]+(\\[[ xX]][ \t]+)?")
private val RESOURCE_LINE = Regex("^!\\[[^\\]]*]\\([^)]*\\)$")

/** One line of preview text for a card: the first non-blank body line that isn't the title
 * itself, with leading Markdown markers (heading, list, quote) stripped. Empty if none. */
internal fun cardSnippet(content: String, title: String): String {
    var titleSkipped = false
    for (raw in content.lineSequence()) {
        var line = raw.trim()
        if (line.isEmpty() || RESOURCE_LINE.matches(line) || line.startsWith("```")) continue
        line = line.removePrefix(">").trim()
        line = ATX_HEADING.replace(line, "")
        line = LIST_MARKER.replace(line, "")
        if (line.isEmpty()) continue
        if (!titleSkipped && line == title.trim()) {
            titleSkipped = true
            continue
        }
        titleSkipped = true
        return line.take(200)
    }
    return ""
}

/**
 * Milestones worth interrupting the user for: anything from today up to [START_UPCOMING_DAYS]
 * ahead (or still running today), plus deadline-like ones from the last [START_OVERDUE_DAYS]
 * days that have passed. Overdue first (oldest first), then upcoming in date order.
 */
internal fun attentionMilestones(
    entries: List<Pair<HolderProject, HolderMilestone>>,
    today: LocalDate,
    zone: ZoneId,
): List<StartMilestone> {
    val lastUpcoming = today.plusDays(START_UPCOMING_DAYS)
    val firstOverdue = today.minusDays(START_OVERDUE_DAYS)
    return entries.mapNotNull { (project, m) ->
        val start = m.day(m.startAt, zone)
        val end = m.endAt?.let { m.day(it, zone) } ?: start
        val ongoing = !start.isAfter(today) && !end.isBefore(today)
        val upcoming = !start.isBefore(today) && !start.isAfter(lastUpcoming)
        val overdue = end.isBefore(today) && !end.isBefore(firstOverdue) &&
            m.displayKind?.trim()?.lowercase() in OVERDUE_KINDS
        if (!ongoing && !upcoming && !overdue) return@mapNotNull null
        StartMilestone(
            projectId = project.projectId,
            projectName = project.name,
            cardId = m.cardId,
            cardTitle = m.cardTitle.orEmpty(),
            milestoneId = m.milestoneId,
            label = milestoneLabel(m),
            dueLabel = if (overdue) overdueLabel(end, today) else dueLabel(if (ongoing) today else start, today),
            overdue = overdue,
            day = if (overdue) end else start,
            startAt = m.startAt,
        )
    }.sortedWith(compareByDescending<StartMilestone> { it.overdue }.thenBy { it.day }.thenBy { it.startAt })
}

/** An all-day date is held as UTC midnight, so it's read in UTC; a timed one in the device zone. */
private fun HolderMilestone.day(epochSeconds: Long, zone: ZoneId): LocalDate =
    if (allDay) Instant.ofEpochSecond(epochSeconds).atOffset(ZoneOffset.UTC).toLocalDate()
    else Instant.ofEpochSecond(epochSeconds).atZone(zone).toLocalDate()

private fun milestoneLabel(m: HolderMilestone): String =
    m.description?.takeIf { it.isNotBlank() }
        ?: listOfNotNull(m.displayKind, m.cardTitle?.takeIf { it.isNotBlank() })
            .joinToString(": ")
            .ifEmpty { "Milestone" }

internal fun dueLabel(day: LocalDate, today: LocalDate): String {
    val days = ChronoUnit.DAYS.between(today, day)
    return when {
        days == 0L -> "Today"
        days == 1L -> "Tomorrow"
        days in 2..6 -> day.dayOfWeek.shortName()
        else -> day.toString()
    }
}

internal fun overdueLabel(day: LocalDate, today: LocalDate): String {
    val days = ChronoUnit.DAYS.between(day, today)
    return if (days == 1L) "Overdue 1 day" else "Overdue $days days"
}

private fun DayOfWeek.shortName(): String = getDisplayName(TextStyle.SHORT, Locale.getDefault())
