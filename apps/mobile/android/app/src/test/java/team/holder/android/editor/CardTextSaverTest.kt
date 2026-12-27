package team.holder.android.editor

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import team.holder.android.contract.ConflictException

class CardTextSaverTest {
    private val writer = FakeWriter()
    private val saver = CardTextSaver(writer, "p", "c", "r1")

    private fun text(content: String, title: String = "T") = CardText(title, content)

    private class Live(var now: CardText) : LiveText {
        /** Typing that happens just before the text is replaced. */
        var beforeReplace: (() -> Unit)? = null

        override fun current() = now

        override suspend fun replace(expected: CardText, merged: CardText): Boolean {
            beforeReplace?.also { beforeReplace = null }?.invoke()
            if (now != expected) return false
            now = merged
            return true
        }
    }

    @Test
    fun anOrdinarySaveLeavesTheTextAloneAndMovesOn() = runBlocking {
        val live = Live(text("mine"))
        writer.duringSave = { live.now = text("mine, typed") }
        saver.save(text("mine"), null, live)
        assertEquals("mine, typed", live.now.content)
        assertEquals("r2", saver.revision)
        assertEquals(listOf("update c: mine"), writer.calls)
    }

    @Test
    fun aClashKeepsBothVersions() = runBlocking {
        writer.clashes = 1
        writer.revision = 7
        val live = Live(text("mine"))
        assertEquals("mine", saver.save(text("mine"), null, live).text.content)
        assertEquals(listOf("keep both c, replacing r7: mine"), writer.calls)
        assertEquals("mine", live.now.content)
        assertEquals("r8", saver.revision)
    }

    @Test
    fun aCardThatMovesOnAgainIsReadAgain() = runBlocking {
        writer.clashes = 1
        writer.keepBothClashes = 2
        saver.save(text("mine"), null)
        assertEquals(listOf("keep both c, replacing r3: mine"), writer.calls)
    }

    @Test
    fun aClashThatCannotBeSettledIsLeftForTheNextTry() {
        writer.clashes = 1
        writer.keepBothClashes = 3
        assertThrows(ConflictException::class.java) { runBlocking { saver.save(text("mine"), null) } }
        assertEquals("r1", saver.revision)
    }

    @Test
    fun typingWhileMergingIsMergedAgain() = runBlocking {
        val live = Live(text("sent"))
        writer.mergedInto = "sent, theirs"
        writer.duringSave = { live.now = text("sent, a") }
        live.beforeReplace = { live.now = text("sent, ab") }
        writer.merges = { _, mine, _ -> "$mine, theirs" }
        saver.save(text("sent"), null, live)
        assertEquals("sent, ab, theirs", live.now.content)
        assertEquals("r2", saver.revision)
    }

    @Test
    fun typingThatClashesWithWhatCameInKeepsBoth() = runBlocking {
        val live = Live(text("sent"))
        writer.mergedInto = "sent, theirs"
        writer.duringSave = { live.now = text("sent, typed") }
        saver.save(text("sent"), null, live)
        // The version replaced is the one just returned, not whatever is there by now.
        assertEquals(listOf("update c: sent", "keep both c, replacing r2: sent, typed"), writer.calls)
        assertEquals("sent, typed", live.now.content)
        assertEquals("r3", saver.revision)
    }

    @Test
    fun aFailedMergeChangesNothing() {
        val live = Live(text("sent"))
        writer.mergedInto = "sent, theirs"
        writer.duringSave = { live.now = text("sent, typed") }
        writer.failMerge = true
        assertThrows(IllegalStateException::class.java) { runBlocking { saver.save(text("sent"), null, live) } }
        assertEquals("sent, typed", live.now.content)
        // Not the returned one: the text never took those changes in.
        assertEquals("r1", saver.revision)
    }

    @Test
    fun aTitleTypedDuringAMergedSaveStays() = runBlocking {
        val live = Live(text("sent"))
        writer.mergedInto = "theirs"
        writer.duringSave = { live.now = text("sent", title = "New") }
        writer.merges = { _, _, theirs -> theirs }
        saver.save(text("sent"), null, live)
        assertEquals(text("theirs", title = "New"), live.now)
    }

    @Test
    fun withoutABaseTheTitleIsSentAsItIs() = runBlocking {
        writer.text = CardText("Old", "Body")
        assertEquals("New", saver.save(CardText("New", "Body"), null).text.title)
    }

    @Test
    fun keepingBothComparesTheTitleWithTheVersionReplaced() = runBlocking {
        writer.text = CardText("New", "New\ntheirs")
        writer.clashes = 1
        assertEquals("Old", saver.save(CardText("Old", "Old\nmine"), "Old").text.title)

        // Renamed without changing its body.
        writer.text = CardText("Renamed", "Old\ntheirs")
        writer.clashes = 1
        assertEquals("Renamed", saver.save(CardText("Old", "Old\nmine"), "Old").text.title)
    }

    @Test
    fun aHeadingTypedDuringASaveIsNoClashWhenTheTitleAlreadyDiffered() = runBlocking {
        writer.text = CardText("New", "Old\nbody")
        writer.merges = { _, mine, _ -> mine }
        val live = Live(CardText("Old", "Old\nbody, more"))
        writer.duringSave = { live.now = CardText("Old x", "Old x\nbody, more") }
        saver.save(live.now, "Old\nbody", live)
        assertEquals(listOf("update c: Old\nbody, more"), writer.calls)
        assertEquals("Old x", live.now.title)
    }

    @Test
    fun aTitleIsOnlySentWhenItsLineChanged() = runBlocking {
        writer.text = CardText("Renamed", "Old")
        assertEquals("Renamed", saver.save(CardText("Old", "Old\nmore"), "Old").text.title)
        assertEquals("Renamed", saver.save(CardText("Old", "Old\nmore still"), "Old\nmore").text.title)
        assertEquals("New", saver.save(CardText("New", "New\nmore still"), "Old\nmore still").text.title)
    }
}
