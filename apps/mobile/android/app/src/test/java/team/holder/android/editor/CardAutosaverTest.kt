package team.holder.android.editor

import java.io.File
import java.nio.file.Files
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import team.holder.android.contract.RepositoryLockedException

class CardAutosaverTest {
    private lateinit var dir: File
    private lateinit var store: EditorRecoveryStore
    private lateinit var scope: CoroutineScope
    private val writer = FakeWriter()

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("recovery").toFile()
        store = EditorRecoveryStore(dir)
        scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    }

    @After
    fun tearDown() {
        scope.cancel()
        dir.deleteRecursively()
    }

    private fun snap(content: String, blank: Boolean = false) =
        EditorSnapshot(title = content.lineSequence().first(), content = content, blank = blank, cursor = content.length)

    private fun autosaver(
        cardId: String? = "c1",
        autosaveMs: Long = 50,
        retry: List<Long> = listOf(30),
        tag: String? = null,
        recoveryKey: String? = null,
        store: EditorRecoveryStore = this.store,
        revision: String = "r1",
        fields: EditorFields? = null,
    ) = CardAutosaver(
        scope = scope,
        writer = writer,
        store = store,
        projectId = "p1",
        parentCardId = null,
        initialCardId = cardId,
        initialRecoveryKey = recoveryKey,
        initialSaved = null,
        newCardTag = tag,
        initialRevision = revision,
        fields = fields,
        autosaveDelayMs = autosaveMs,
        retryDelaysMs = retry,
    )

    @Test
    fun editIsSavedAfterThePauseWithoutAnyExplicitSave() = runBlocking {
        val saver = autosaver()
        saver.markSaved(snap("Original"))
        saver.onEdited(snap("Original plus more"))
        delay(300)
        assertEquals(listOf("update c1: Original plus more"), writer.calls)
        assertTrue("recovery copy removed once saved", store.all().isEmpty())
    }

    @Test
    fun recoveryCopyIsWrittenOnTheKeypressItself() {
        val saver = autosaver(autosaveMs = 10_000)
        saver.markSaved(snap("Original"))
        saver.onEdited(snap("Typed text"))
        // No waiting: the copy must already be on disk when onEdited returns.
        assertTrue(writer.calls.isEmpty())
        val copy = store.read(EditorRecoveryStore.keyFor("p1", "c1"))
        assertEquals("Typed text", copy?.content)
    }

    @Test
    fun writeRecoveryNowIsImmediate() {
        val saver = autosaver(autosaveMs = 10_000)
        saver.markSaved(snap("Original"))
        saver.onEdited(snap("Typed just before the process died"))
        saver.writeRecoveryNow()
        assertEquals("Typed just before the process died", store.all().single().content)
    }

    @Test
    fun unchangedTextIsNotSaved() = runBlocking {
        val saver = autosaver()
        saver.markSaved(snap("Same"))
        saver.onEdited(snap("Same"))
        assertTrue(saver.flush())
        assertTrue(writer.calls.isEmpty())
    }

    @Test
    fun flushSavesImmediatelyAndOnlyOnce() = runBlocking {
        val saver = autosaver(autosaveMs = 10_000)
        saver.markSaved(snap("A"))
        saver.onEdited(snap("AB"))
        assertTrue(saver.flush())
        assertTrue(saver.flush())
        assertEquals(listOf("update c1: AB"), writer.calls)
    }

    @Test
    fun newCardIsCreatedOnceThenUpdated() = runBlocking {
        val saver = autosaver(cardId = null)
        saver.onEdited(snap("First words"))
        assertTrue(saver.flush())
        saver.onEdited(snap("First words and more"))
        assertTrue(saver.flush())
        assertEquals(listOf("create: First words", "update new-1: First words and more"), writer.calls)
        assertEquals("new-1", saver.cardId)
        assertEquals(EditorRecoveryStore.keyFor("p1", "new-1"), saver.recoveryKey)
    }

    @Test
    fun blankNewCardIsNeverCreated() = runBlocking {
        val saver = autosaver(cardId = null)
        saver.onEdited(snap("", blank = true))
        assertTrue(saver.flush())
        assertTrue(writer.calls.isEmpty())
        assertNull(saver.cardId)
    }

    @Test
    fun blankNewCardLeavesNoRecoveryCopyWhenTheAppStops() {
        val saver = autosaver(cardId = null)
        saver.onEdited(snap("# Untitled", blank = true))
        saver.writeRecoveryNow()
        // A copy here would be replayed as an empty card on the next start.
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun ensureCreatedCreatesEvenWithNothingTyped() = runBlocking {
        val saver = autosaver(cardId = null)
        assertEquals("new-1", saver.ensureCreated(snap("Untitled", blank = true)))
        assertEquals(listOf("create: Untitled"), writer.calls)
    }

    @Test
    fun aLockedProjectSavesOnceItsLocksAreRemoved() = runBlocking {
        writer.locked = true
        val statuses = mutableListOf<CardAutosaver.Status>()
        val saver = CardAutosaver(
            scope, writer, store, "p1", parentCardId = null, initialCardId = "c1",
            initialSaved = null, onStatus = { statuses += it }, retryDelaysMs = listOf(60_000),
        )
        saver.markSaved(snap("Original"))
        saver.onEdited(snap("Original plus more"))

        assertFalse(saver.flush())
        assertTrue((statuses.last() as CardAutosaver.Status.Failed).locked)
        assertEquals("the text is kept meanwhile", "Original plus more", store.all().single().content)

        assertTrue(saver.removeLocksAndSave())
        assertEquals(listOf("clear locks p1", "update c1: Original plus more"), writer.calls)
        assertEquals(CardAutosaver.Status.Saved, statuses.last())
    }

    @Test
    fun aLockWhileTaggingANewCardIsStillReportedAsALock() = runBlocking {
        val statuses = mutableListOf<CardAutosaver.Status>()
        val saver = CardAutosaver(
            scope, writer, store, "p1", parentCardId = null, initialCardId = null, newCardTag = "soil",
            initialSaved = null, onStatus = { statuses += it }, retryDelaysMs = listOf(60_000),
            onCardCreated = { writer.locked = true },
        )
        saver.onEdited(snap("New"))

        assertFalse(saver.flush())
        assertTrue((statuses.last() as CardAutosaver.Status.Failed).locked)
        assertTrue(saver.removeLocksAndSave())
        assertEquals(listOf("create: New", "clear locks p1", "tag new-1: soil"), writer.calls)
    }

    @Test
    fun failedSaveKeepsTheCopyAndRetries() = runBlocking {
        writer.failNext = 1
        val saver = autosaver(autosaveMs = 10_000)
        saver.markSaved(snap("A"))
        saver.onEdited(snap("Precious"))
        assertFalse(saver.flush())
        assertEquals("Precious", store.all().single().content)
        delay(300) // the retry
        assertEquals(listOf("update c1: Precious"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun discardEmptyTrashesACreatedCardAndStopsFurtherSaves() = runBlocking {
        val saver = autosaver(cardId = null)
        saver.onEdited(snap("x"))
        saver.flush()
        saver.discardEmpty()
        saver.onEdited(snap("after discard"))
        assertTrue(saver.flush())
        assertEquals(listOf("create: x", "trash new-1"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun restoredRecoveryKeyIsReused() {
        val saver = CardAutosaver(
            scope = scope, writer = writer, store = store, projectId = "p1", parentCardId = null,
            initialCardId = null, initialRecoveryKey = "new_restored", initialSaved = null,
        )
        assertEquals("new_restored", saver.recoveryKey)
    }

    @Test
    fun savesFollowOnFromEachOther() = runBlocking {
        val saver = autosaver(revision = "r1")
        saver.markSaved(snap("Original"))
        saver.onEdited(snap("One"))
        assertEquals("r1", store.all().single().baseRevision)
        assertTrue(saver.flush())
        saver.onEdited(snap("Two"))
        assertTrue(saver.flush())
        assertEquals(listOf("r1", "r2"), writer.bases)
    }

    @Test
    fun aNewCardsNextSaveFollowsOnFromItsCreation() = runBlocking {
        val saver = autosaver(cardId = null)
        saver.onEdited(snap("One"))
        assertTrue(saver.flush())
        saver.onEdited(snap("Two"))
        assertTrue(saver.flush())
        assertEquals(listOf("r2"), writer.bases)
    }

    @Test
    fun changesMadeElsewhereAreShownAndNotSavedAgain() = runBlocking {
        val fields = FakeFields(snap("mine"))
        val saver = autosaver(fields = fields, autosaveMs = 10_000)
        saver.markSaved(snap("Original"))
        writer.mergedInto = "mine and theirs"
        saver.onEdited(fields.snapshot())
        assertTrue(saver.flush())
        assertEquals("mine and theirs", fields.now.content)

        // The editor reports its new text, as after any change to its fields.
        saver.onEdited(fields.snapshot())
        assertTrue(saver.flush())
        assertEquals(listOf("update c1: mine"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun textTypedDuringAMergedSaveIsKeptAndSavedNext() = runBlocking {
        val fields = FakeFields(snap("sent"))
        val saver = autosaver(fields = fields, autosaveMs = 50)
        saver.markSaved(snap("Original"))
        writer.mergedInto = "sent, theirs"
        writer.duringSave = { fields.now = snap("sent, typed") }
        writer.merges = { base, mine, theirs ->
            assertEquals(listOf("sent", "sent, typed", "sent, theirs"), listOf(base, mine, theirs))
            "sent, typed, theirs"
        }
        saver.onEdited(fields.snapshot())
        assertTrue(saver.flush())
        assertEquals("sent, typed, theirs", fields.now.content)
        // Not in the card yet, so still in a copy, which says what it follows on from.
        assertEquals("sent, typed, theirs", store.all().single().content)
        assertEquals("r2", store.all().single().baseRevision)

        delay(400)
        assertEquals(listOf("update c1: sent", "update c1: sent, typed, theirs"), writer.calls)
        assertEquals("r2", writer.bases.last())
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun aCopyIsSavedFromTheStateItWasWrittenFrom() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", "c", null, "T", "typed", 0, 1, baseRevision = "r-old"))
        assertTrue(replay(store) { "changed since" }.single().saved)
        assertEquals(listOf("r-old"), writer.bases)
    }

    @Test
    fun storeRoundTripsAndListsOldestFirst() {
        store.write(EditorRecoveryStore.Draft("b", "p", null, "parent", "T2", "two", 3, updatedAt = 2))
        store.write(EditorRecoveryStore.Draft("a", "p", "c", null, "T1", "one", 1, updatedAt = 1))
        val all = store.all()
        assertEquals(listOf("a", "b"), all.map { it.key })
        assertEquals("c", all[0].cardId)
        assertNull(all[1].cardId)
        assertEquals("parent", all[1].parentCardId)
        assertEquals(3, all[1].cursor)
    }

    @Test(expected = IllegalArgumentException::class)
    fun storeRejectsPathLikeKeys() {
        store.remove("../escape")
    }

    @Test
    fun replayKeepsTheCopyOfACardItCannotRead() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", "c-damaged", null, "T", "text", 0, 1))
        store.write(EditorRecoveryStore.Draft("k2", "p", "c-gone", null, "T", "wanted", 0, 2))
        replay(store) { cardId ->
            if (cardId == "c-gone") null else throw IllegalStateException("damaged")
        }
        assertEquals(listOf("create: wanted"), writer.calls)
        assertEquals(listOf("k1"), store.all().map { it.key })
    }

    @Test
    fun replayUpdatesChangedCardsCreatesOrphansAndClearsCopies() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", "c-live", null, "Live", "new text", 0, 1))
        store.write(EditorRecoveryStore.Draft("k2", "p", "c-same", null, "Same", "unchanged", 0, 2))
        store.write(EditorRecoveryStore.Draft("k3", "p", null, null, "Fresh", "never created", 0, 3))
        store.write(EditorRecoveryStore.Draft("k4", "p", "c-trashed", null, "Gone", "still wanted", 0, 4))
        val outcomes = replay(store) { cardId ->
            when (cardId) {
                "c-live" -> "old text"
                "c-same" -> "unchanged"
                else -> null
            }
        }
        assertEquals(
            listOf("update c-live: new text", "create: never created", "create: still wanted"),
            writer.calls,
        )
        assertTrue(outcomes.all { it.saved })
        assertEquals("new-1", outcomes.single { it.key == "k3" }.cardId)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun replayKeepsCopiesItCouldNotSave() = runBlocking {
        writer.failNext = 1
        store.write(EditorRecoveryStore.Draft("k1", "p", "c", null, "T", "text", 0, 1))
        val outcomes = replay(store) { "older" }
        assertFalse(outcomes.single().saved)
        assertNotNull(store.read("k1"))
    }

    @Test
    fun aNewCardsTagIsAddedOnceAsPartOfItsFirstSave() = runBlocking {
        val saver = autosaver(cardId = null, tag = "soil")
        saver.onEdited(snap("Worms"))
        assertEquals("soil", store.all().single().tag)
        assertTrue(saver.flush())
        saver.onEdited(snap("Worms again"))
        assertTrue(saver.flush())
        assertEquals(listOf("create: Worms", "tag new-1: soil", "update new-1: Worms again"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun aTagThatCouldNotBeAddedIsReportedKeptAndRetriedOnTheSameCard() = runBlocking {
        writer.failTags = 1
        val statuses = java.util.Collections.synchronizedList(mutableListOf<CardAutosaver.Status>())
        val saver = CardAutosaver(
            scope = scope, writer = writer, store = store, projectId = "p1", parentCardId = null,
            initialCardId = null, initialSaved = null, newCardTag = "soil",
            onStatus = { statuses += it }, retryDelaysMs = listOf(200),
        )
        saver.onEdited(snap("Worms"))
        assertFalse(saver.flush())
        assertEquals(CardAutosaver.Status.Failed("couldn't add #soil"), statuses.last())
        val copy = store.all().single()
        assertEquals("new-1", copy.cardId)
        assertEquals("soil", copy.tag)
        delay(500) // the retry
        assertEquals(listOf("create: Worms", "tag new-1: soil"), writer.calls)
        assertEquals(CardAutosaver.Status.Saved, statuses.last())
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun aRecreatedEditorFindsTheTagStillToAdd() = runBlocking {
        writer.failTags = 1
        val first = autosaver(cardId = null, tag = "soil", retry = listOf(60_000))
        first.onEdited(snap("Worms"))
        assertFalse(first.flush())
        val second = autosaver(cardId = "new-1", tag = "soil", recoveryKey = first.recoveryKey)
        second.markSaved(snap("Worms"))
        assertTrue(second.flush())
        // With the tag added, one more like it adds nothing.
        val third = autosaver(cardId = "new-1", tag = "soil", recoveryKey = first.recoveryKey)
        third.markSaved(snap("Worms"))
        assertTrue(third.flush())
        assertEquals(listOf("create: Worms", "tag new-1: soil"), writer.calls)
    }

    @Test
    fun replayAddsTheTagAndNeverCreatesTheCardTwice() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", null, null, "Worms", "Worms", 0, 1, tag = "soil"))
        writer.failTags = 1
        val failed = replay(store) { null }.single()
        assertFalse(failed.saved)
        assertEquals("k1", failed.key)
        assertEquals("new-1", failed.cardId)
        // Kept where the new card's editor looks for it.
        assertEquals("soil", store.read(EditorRecoveryStore.keyFor("p", "new-1"))?.tag)
        assertNull(store.read("k1"))
        val outcome = replay(store) { cardId -> "Worms".takeIf { cardId == "new-1" } }.single()
        assertTrue(outcome.saved)
        assertEquals("new-1", outcome.cardId)
        assertEquals(listOf("create: Worms", "tag new-1: soil"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun aCopyKeptForItsTagNeverChangesTheText() = runBlocking {
        writer.failTags = 1
        val saver = autosaver(cardId = null, tag = "soil", retry = listOf(60_000))
        saver.onEdited(snap("Worms"))
        assertFalse(saver.flush())
        assertTrue(store.all().single().textSaved)
        // The card was edited since.
        assertTrue(replay(store) { "Newer" }.single().saved)
        assertEquals(listOf("create: Worms", "tag new-1: soil"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun stoppingBeforeTheOldCopyIsRemovedNeverCreatesTheCardTwice() = runBlocking {
        // An old copy that can't be removed is what stopping there leaves behind.
        val stuck = object : EditorRecoveryStore(dir) {
            override fun remove(key: String) {
                if (!key.startsWith("new_") && key != "k1") super.remove(key)
            }
        }
        writer.failTags = 1
        val saver = autosaver(cardId = null, tag = "soil", retry = listOf(60_000), store = stuck)
        saver.onEdited(snap("Worms"))
        assertFalse(saver.flush())
        assertEquals(2, store.all().size)
        assertTrue(replay(store) { "Newer" }.all { it.saved })
        assertEquals(listOf("create: Worms", "tag new-1: soil", "tag new-1: soil"), writer.calls)
        assertTrue(store.all().isEmpty())

        // The same while replaying.
        writer.calls.clear()
        store.write(EditorRecoveryStore.Draft("k1", "p", null, null, "Worms", "Worms", 0, 1, "soil"))
        writer.failTags = 1
        replay(stuck) { null }
        assertEquals(2, store.all().size)
        replay(store) { "Newer" }
        assertEquals(listOf("create: Worms", "tag new-2: soil", "tag new-2: soil"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun aCopyKeptForItsTagIsDroppedWithItsCard() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", "gone", null, "Worms", "Worms", 0, 1, "soil", textSaved = true))
        assertNull(replay(store) { null }.single().cardId)
        assertTrue(writer.calls.isEmpty())
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun replayWritesTextOnceWhenOnlyTheTagFails() = runBlocking {
        store.write(EditorRecoveryStore.Draft(EditorRecoveryStore.keyFor("p", "c"), "p", "c", null, "Worms", "Worms", 0, 1, "soil"))
        writer.failTags = 1
        assertFalse(replay(store) { "older" }.single().saved)
        assertTrue(replay(store) { "Newer" }.single().saved)
        assertEquals(listOf("update c: Worms", "tag c: soil"), writer.calls)
        assertTrue(store.all().isEmpty())
    }

    @Test
    fun replayNeverCreatesTheCardTwiceWhenTheCopyCannotBeWritten() = runBlocking {
        store.write(EditorRecoveryStore.Draft("k1", "p", null, null, "Worms", "Worms", 0, 1, "soil"))
        writer.failTags = 1
        // A folder in its place stops the new copy being written.
        val blocked = File(dir, EditorRecoveryStore.keyFor("p", "new-1") + ".json").apply { mkdirs() }
        File(blocked, "in-the-way").writeText("")
        assertFalse(replay(store) { null }.single().saved)
        replay(store) { null }
        assertEquals(listOf("create: Worms"), writer.calls)
    }

    private suspend fun replay(
        store: EditorRecoveryStore,
        content: (cardId: String) -> String?,
    ): List<RecoveryReplay.Outcome> {
        writer.cards = content
        return RecoveryReplay.replay(store, writer)
    }

    private class FakeFields(@Volatile var now: EditorSnapshot) : EditorFields {
        override fun snapshot() = now

        override suspend fun replace(expected: CardText, merged: CardText): Boolean {
            if (now.text != expected) return false
            now = now.copy(title = merged.title, content = merged.content)
            return true
        }
    }
}
