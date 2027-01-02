package team.holder.android

import team.holder.android.contract.HistoryAttribution
import team.holder.android.contract.HistoryAttributionState
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.ui.screens.shownLines

class HolderModelTest {
    @Test
    fun project_preservesNullableRemoteAndUsesValueEquality() {
        val project = HolderProject(
            projectId = "project-1",
            name = "Home",
            gitRemoteUrl = null,
            privacyMode = "plain",
        )

        assertNull(project.gitRemoteUrl)
        assertEquals(project, project.copy())
    }

    @Test
    fun home_isTheMarkedProjectElseOneOfThatName() {
        val named = HolderProject("a", "Home", null, "plain")
        val work = HolderProject("b", "Work", null, "plain")
        val marked = HolderProject("c", "My things", null, "encrypted_git", isHome = true, canBeShared = false)

        assertEquals(marked, listOf(named, work, marked).home())
        assertEquals(listOf(marked, named, work), listOf(named, work, marked).homeFirst())
        assertEquals(listOf(named, work), listOf(work, named).homeFirst())
        assertNull(listOf(work).home())
        assertEquals(listOf(work), listOf(work).homeFirst())
    }

    @Test
    fun card_preservesNullableParentAndUsesValueEquality() {
        val card = HolderCard(
            cardId = "card-1",
            projectId = "project-1",
            title = "Welcome",
            parentCardId = null,
            createdAt = 1_700_000_000L,
            updatedAt = 1_700_000_000L,
            sortKey = 0.0,
        )

        assertNull(card.parentCardId)
        assertEquals(card, card.copy())
    }

    @Test
    fun searchResult_preservesAllDisplayedFields() {
        val result = HolderSearchResult(
            cardId = "card-1",
            title = "Welcome",
            snippet = "A matching excerpt",
        )

        assertEquals("card-1", result.cardId)
        assertEquals("Welcome", result.title)
        assertEquals("A matching excerpt", result.snippet)
    }

    @Test
    fun cardHistoryEntry_preservesGroupedSavesAndVisibleParentOids() {
        val save = HolderCardHistorySave(
            oid = "a".repeat(40),
            parentOids = listOf("b".repeat(40)),
            authoredAt = 1_700_000_000L,
            committedAt = 1_700_000_010L,
            message = "Update card Knife care",
        )
        val entry = HolderCardHistoryEntry(
            firstOid = "b".repeat(40),
            lastOid = "a".repeat(40),
            parentOids = listOf("b".repeat(40)),
            visibleParentOids = emptyList(),
            authorName = "Ezra",
            authorEmail = "ezra@example.com",
            startedAt = 1_700_000_000L,
            endedAt = 1_700_000_010L,
            kind = "updated",
            summary = "Edited card",
            commitCount = 2,
            isMerge = false,
            saves = listOf(save, save.copy(oid = "c".repeat(40))),
        )

        assertEquals(2, entry.commitCount)
        assertEquals(2, entry.saves.size)
        assertEquals(emptyList<String>(), entry.visibleParentOids)
        assertEquals(entry, entry.copy())
    }

    @Test
    fun historyCredits_useTheExactSaveAndKeepTheRecordedPairReadableWithoutPeople() {
        val first = HistoryAttribution(HistoryAttributionState.RESOLVED, "first", "Robert Jones")
        val save = HolderCardHistorySave("a", emptyList(), 0, 5, "Edit", first)
        val second = save.copy(oid = "b", attribution = first.copy(identityId = "second"))
        val entry = HolderCardHistoryEntry("a", "b", emptyList(), emptyList(),
            "bob", "bob@example.org", 5, 6, "updated", "Edited", 2, false,
            listOf(save, second), HistoryAttribution(HistoryAttributionState.MIXED))
        assertEquals("Mixed attribution · bob", entry.authorCredit())
        assertEquals("Robert Jones · first", entry.creditWithId(save.attribution))
        assertEquals("Robert Jones · second", entry.creditWithId(second.attribution))
        val samePerson = listOf(entry.copy(attribution = first), entry.copy(authorName = "B. Jones", attribution = first))
        assertTrue(samePerson.sharedAuthorNames().isEmpty())
        assertEquals(setOf("Robert Jones"), (samePerson + entry.copy(attribution = second.attribution)).sharedAuthorNames())
        assertEquals("bob", entry.authorCredit(null))
        assertEquals("bob", entry.authorCredit(first.copy(displayName = " ")))
        assertEquals("Competing claims · bob", entry.authorCredit(HistoryAttribution(HistoryAttributionState.AMBIGUOUS)))
        val unknown = HistoryAttribution(HistoryAttributionState.UNKNOWN)
        assertEquals("Anonymous", entry.copy(authorName = "Holder", authorEmail = "holder@localhost").authorCredit(unknown))
        assertEquals("Unknown author", entry.copy(authorName = "", authorEmail = "").authorCredit(unknown))
    }

    @Test
    fun cardHistoryPage_preservesNullableHeadAndCursorForPagination() {
        val page = HolderCardHistoryPage(
            headOid = null,
            entries = emptyList(),
            nextCursor = null,
            scanLimited = true,
        )

        assertNull(page.headOid)
        assertNull(page.nextCursor)
        assertTrue(page.scanLimited)
    }

    @Test
    fun cardHistoryVersion_reportsAbsentPreCreationStateAsNotExisting() {
        val version = HolderCardHistoryVersion(exists = false, oid = "", title = "", body = "")

        assertFalse(version.exists)
        assertEquals("", version.oid)
    }

    @Test
    fun cardHistoryDiffLine_preservesNullableLineNumbersForAddedAndRemovedLines() {
        val added = HolderCardHistoryDiffLine(origin = "+", text = "new text", oldLine = null, newLine = 3L)
        val removed = HolderCardHistoryDiffLine(origin = "-", text = "old text", oldLine = 3L, newLine = null)

        assertNull(added.oldLine)
        assertEquals(3L, added.newLine)
        assertEquals(3L, removed.oldLine)
        assertNull(removed.newLine)
    }

    @Test
    fun cardHistoryComparison_preservesTruncationAndSummary() {
        val comparison = HolderCardHistoryComparison(
            from = HolderCardHistoryVersion(exists = false, oid = "", title = "", body = ""),
            to = HolderCardHistoryVersion(exists = true, oid = "a".repeat(40), title = "Knife care", body = "..."),
            summary = "Card created",
            lines = emptyList(),
            truncated = true,
        )

        assertFalse(comparison.from.exists)
        assertTrue(comparison.to.exists)
        assertTrue(comparison.truncated)
    }

    @Test
    fun shownLines_putsChangedTagsAboveTheText() {
        val version = HolderCardHistoryVersion(exists = true, oid = "a".repeat(40), title = "Heap", body = "new")
        val text = HolderCardHistoryDiffLine(origin = "+", text = "new", oldLine = null, newLine = 1L)
        val plain = HolderCardHistoryComparison(version, version, "Edited", listOf(text), truncated = false)
        assertEquals(listOf(text), shownLines(plain))
        val tagged = plain.copy(addedTags = listOf("worms", "garden/roses"), removedTags = listOf("soil"))
        assertEquals(
            listOf("- Tags: #soil", "+ Tags: #worms #garden/roses", "  ", "+ new"),
            shownLines(tagged).map { "${it.origin} ${it.text}" },
        )
        assertEquals(1, shownLines(tagged.copy(removedTags = emptyList(), lines = emptyList())).size)
    }

    @Test
    fun gitResults_preserveNullableErrorsAndCounters() {
        val push = GitPushResult(
            status = "ok",
            aheadCount = 2,
            behindCount = 0,
            errorMessage = null,
        )
        val pull = GitPullResult(
            status = "conflicts_resolved",
            errorMessage = "",
            conflictsResolved = 1,
        )

        assertNull(push.errorMessage)
        assertEquals(2, push.aheadCount)
        assertEquals(1, pull.conflictsResolved)
        assertEquals("", pull.errorMessage)
    }

    @Test
    fun gitSyncIfDueResult_preservesNullableErrorsAndConflictCount() {
        val result = GitSyncIfDueResult(
            pullAttempted = true,
            pullStatus = "succeeded",
            pullError = null,
            pullConflictsResolved = 2,
            pushAttempted = false,
            pushStatus = null,
            pushError = null,
        )

        assertNull(result.pullError)
        assertEquals(2, result.pullConflictsResolved)
        assertFalse(result.pushAttempted)
        assertNull(result.pushStatus)
    }
}
