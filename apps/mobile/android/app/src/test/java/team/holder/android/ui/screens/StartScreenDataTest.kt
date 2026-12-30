package team.holder.android.ui.screens

import java.time.LocalDate
import java.time.ZoneId
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.HolderMilestone
import team.holder.android.HolderProject
import team.holder.android.contract.CardListItem
import team.holder.android.contract.ContractException
import team.holder.android.contract.KeyMissingException
import team.holder.android.contract.KeyringUnavailableException

class StartScreenDataTest {
    private val zone = ZoneId.of("Europe/London")
    private val today = LocalDate.of(2026, 11, 25) // a Wednesday
    private val home = HolderProject("p-home", "Home", null, "plain")
    private val work = HolderProject("p-work", "Work", null, "plain")

    private fun allDay(id: String, day: LocalDate, kind: String? = null, description: String? = null, end: LocalDate? = null) =
        HolderMilestone(
            milestoneId = id,
            cardId = "card-$id",
            startAt = day.atStartOfDay().toEpochSecond(ZoneOffset.UTC),
            endAt = end?.atStartOfDay()?.toEpochSecond(ZoneOffset.UTC),
            allDay = true,
            kind = kind,
            description = description,
            createdAt = 0,
            updatedAt = 0,
            cardTitle = "Card $id",
        )

    @Test
    fun cardSnippet_skipsTitleHeadingAndBlankLines() {
        assertEquals("Oat milk, coffee", cardSnippet("# Shopping\n\nOat milk, coffee\nmore", "Shopping"))
    }

    @Test
    fun cardSnippet_usesFirstLineWhenItIsNotTheTitle() {
        assertEquals("Body first", cardSnippet("Body first\nsecond", "Separate title"))
    }

    @Test
    fun cardSnippet_stripsListQuoteAndTaskMarkers() {
        assertEquals("Ring the plumber", cardSnippet("# T\n- [ ] Ring the plumber", "T"))
        assertEquals("A quote", cardSnippet("# T\n> A quote", "T"))
        assertEquals("Numbered", cardSnippet("# T\n1. Numbered", "T"))
    }

    @Test
    fun cardSnippet_skipsResourceLinesAndCodeFences() {
        assertEquals("After", cardSnippet("# T\n![photo](holder://resource/1)\n```\nAfter", "T"))
    }

    @Test
    fun cardSnippet_emptyWhenOnlyTitle() {
        assertEquals("", cardSnippet("# Only a title\n\n", "Only a title"))
    }

    private fun recent(project: HolderProject, id: String, updatedAt: Long) =
        StartRecentCard(project.projectId, project.name, id, id.uppercase(), "", updatedAt)

    /** Serves each project's cards newest first, [pageSize] at a time, counting the fetches. */
    private class FakeProjects(cards: List<StartRecentCard>, private val pageSize: Int) {
        private val byProject = cards.groupBy { it.projectId }.mapValues { (_, c) -> c.sortedByDescending { it.updatedAt } }
        var fetches = 0

        fun fetch(source: RecentSource): RecentPage {
            fetches++
            val all = byProject[source.project.projectId].orEmpty()
            val from = source.cursor?.toInt() ?: 0
            val to = minOf(from + pageSize, all.size)
            return RecentPage(all.subList(from, to), if (to < all.size) to.toString() else null)
        }
    }

    @Test
    fun startReloadCount_restoresWhatWasShowingWithinBounds() {
        assertEquals(START_RECENT_PAGE, startReloadCount(0))
        assertEquals(120, startReloadCount(120))
        assertEquals(START_RELOAD_MAX, startReloadCount(3000))
    }

    @Test
    fun takeRecent_mergesProjectsNewestFirstAcrossPages() {
        // Home's newest cards are older than all of Work's first page and newer than its second,
        // so the order is only right if Work's second page is fetched before Home's cards are taken.
        val cards = listOf(
            recent(work, "w1", 900), recent(work, "w2", 800), recent(work, "w3", 300), recent(work, "w4", 100),
            recent(home, "h1", 700), recent(home, "h2", 500), recent(home, "h3", 200),
        )
        val fake = FakeProjects(cards, pageSize = 2)
        val (taken, sources) = takeRecent(listOf(RecentSource(home), RecentSource(work)), 10, fake::fetch)
        assertEquals(listOf("w1", "w2", "h1", "h2", "w3", "h3", "w4"), taken.map { it.cardId })
        assertTrue(sources.allShown())
    }

    @Test
    fun takeRecent_carriesOnWhereTheLastPageStopped() {
        val cards = (1..9).map { recent(if (it % 3 == 0) work else home, "c$it", 1000L - it) }
        val whole = takeRecent(listOf(RecentSource(home), RecentSource(work)), 9, FakeProjects(cards, 2)::fetch).first

        val fake = FakeProjects(cards, 2)
        val (first, sources) = takeRecent(listOf(RecentSource(home), RecentSource(work)), 4, fake::fetch)
        assertFalse(sources.allShown())
        val (second, rest) = takeRecent(sources, 4, fake::fetch)
        val (third, done) = takeRecent(rest, 4, fake::fetch)
        assertEquals(whole.map { it.cardId }, (first + second + third).map { it.cardId })
        assertEquals(1, third.size)
        assertTrue(done.allShown())
    }

    @Test
    fun takeRecent_fetchesOnlyWhatItNeeds() {
        val cards = (1..100).map { recent(home, "c$it", 1000L - it) }
        val fake = FakeProjects(cards, pageSize = 30)
        takeRecent(listOf(RecentSource(home)), 30, fake::fetch)
        assertEquals(1, fake.fetches)
    }

    @Test
    fun takeRecent_skipsAPageWithNothingToShow() {
        // A page can come back empty but with more after it, when every card on it was deleted.
        val pages = mapOf(null to RecentPage(emptyList(), "1"), "1" to RecentPage(listOf(recent(home, "a", 1)), null))
        val (taken, sources) = takeRecent(listOf(RecentSource(home)), 5) { pages.getValue(it.cursor) }
        assertEquals(listOf("a"), taken.map { it.cardId })
        assertTrue(sources.allShown())
    }

    @Test
    fun takeRecent_stopsWhenAnEmptyPageDoesNotMoveOn() {
        var fetches = 0
        val (taken, sources) = takeRecent(listOf(RecentSource(home, cursor = "x")), 5) {
            fetches++
            RecentPage(emptyList(), "x")
        }
        assertTrue(taken.isEmpty())
        assertTrue(sources.allShown())
        assertEquals(1, fetches)
    }

    @Test
    fun attention_includesTodayAndUpcomingWithinWindow() {
        val result = attentionMilestones(
            listOf(
                home to allDay("today", today),
                home to allDay("in3", today.plusDays(3)),
                home to allDay("in4", today.plusDays(4)),
            ),
            today,
            zone,
        )
        assertEquals(listOf("today", "in3"), result.map { it.milestoneId })
        assertEquals("Today", result[0].dueLabel)
    }

    @Test
    fun attention_pastDueDateWithNoKindIsOverdueAndLabelledDue() {
        val due = allDay("due", today.minusDays(1)).copy(role = "due", hasSpan = false, cardTitle = "Tax return")
        val result = attentionMilestones(listOf(home to due), today, zone)
        assertTrue(result.single().overdue)
        assertEquals("Due: Tax return", result.single().label)
    }

    @Test
    fun attention_pastDeadlineIsOverdueButPastAppointmentIsDropped() {
        val result = attentionMilestones(
            listOf(
                work to allDay("deadline", today.minusDays(2), kind = "Deadline"),
                home to allDay("appointment", today.minusDays(1), kind = "Appointment"),
                work to allDay("tooOld", today.minusDays(8), kind = "Deadline"),
            ),
            today,
            zone,
        )
        assertEquals(listOf("deadline"), result.map { it.milestoneId })
        assertTrue(result.single().overdue)
        assertEquals("Overdue 2 days", result.single().dueLabel)
    }

    @Test
    fun attention_ongoingSpanCountsAsToday() {
        val result = attentionMilestones(
            listOf(home to allDay("trip", today.minusDays(2), kind = "Event", end = today.plusDays(1))),
            today,
            zone,
        )
        assertEquals("Today", result.single().dueLabel)
    }

    @Test
    fun attention_overdueFirstThenByDate() {
        val result = attentionMilestones(
            listOf(
                home to allDay("tomorrow", today.plusDays(1)),
                home to allDay("today", today),
                work to allDay("late", today.minusDays(1), kind = "deadline"),
            ),
            today,
            zone,
        )
        assertEquals(listOf("late", "today", "tomorrow"), result.map { it.milestoneId })
    }

    @Test
    fun attention_labelPrefersDescriptionThenKindAndCardTitle() {
        val result = attentionMilestones(
            listOf(
                home to allDay("a", today, description = "Submit draft"),
                home to allDay("b", today.plusDays(1), kind = "MOT"),
            ),
            today,
            zone,
        )
        assertEquals(listOf("Submit draft", "MOT: Card b"), result.map { it.label })
    }

    @Test
    fun dueLabel_namesNearDays() {
        assertEquals("Today", dueLabel(today, today))
        assertEquals("Tomorrow", dueLabel(today.plusDays(1), today))
        assertEquals(today.plusDays(2).dayOfWeek.getDisplayName(java.time.format.TextStyle.SHORT, java.util.Locale.getDefault()),
            dueLabel(today.plusDays(2), today))
    }

    @Test
    fun overdueLabel_singularAndPlural() {
        assertEquals("Overdue 1 day", overdueLabel(today.minusDays(1), today))
        assertEquals("Overdue 3 days", overdueLabel(today.minusDays(3), today))
    }

    private fun listed(id: String, content: String? = null) = CardListItem(
        cardId = id, projectId = "p-home", title = "Card $id", relPath = "cards/$id.md",
        sortKey = 0.0, createdAt = 0, updatedAt = 0, content = content,
    )

    @Test
    fun recentItems_useTheListingWithBodiesWhenItReadsThemAll() {
        val items = recentItemsReadingEachBodyOnFailure(
            withContent = { listOf(listed("a", "Body a")) },
            withoutContent = { error("not needed") },
            content = { error("not needed") },
        )
        assertEquals(listOf("Body a"), items.map { it.content })
    }

    @Test
    fun recentItems_oneUnreadableBodyLeavesOnlyThatPreviewOut() {
        val items = recentItemsReadingEachBodyOnFailure(
            withContent = { throw ContractException(4040, "card content missing") },
            withoutContent = { listOf(listed("a"), listed("bad"), listed("c")) },
            content = { if (it.cardId == "bad") throw ContractException(5000, "envelope invalid") else "Body ${it.cardId}" },
        )
        assertEquals(listOf("a", "bad", "c"), items.map { it.cardId })
        assertEquals(listOf("Body a", null, "Body c"), items.map { it.content })
    }

    @Test
    fun recentItems_aMissingKeyStillFails() {
        assertThrows(KeyMissingException::class.java) {
            recentItemsReadingEachBodyOnFailure(
                withContent = { throw KeyMissingException("no key") },
                withoutContent = { listOf(listed("a")) },
                content = { "Body" },
            )
        }
    }

    @Test
    fun readableProjects_leaveOutTheLockedOnes() {
        val readable = readableProjects(listOf(home, work)) {
            if (it == work) throw KeyringUnavailableException("locked")
        }
        assertEquals(listOf(home), readable)
        // A damaged card isn't a locked project.
        assertEquals(listOf(home, work), readableProjects(listOf(home, work)) { throw ContractException(5000, "damaged") })
        assertEquals(emptyList<HolderProject>(), readableProjects(emptyList()) {})
    }

    @Test
    fun readableProjects_failWhenAllAreLocked() {
        assertThrows(KeyMissingException::class.java) {
            readableProjects(listOf(home, work)) { throw KeyMissingException("no key") }
        }
    }
}
