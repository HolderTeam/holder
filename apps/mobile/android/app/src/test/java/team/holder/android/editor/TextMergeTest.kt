package team.holder.android.editor

import org.junit.Assert.assertEquals
import org.junit.Test

class TextMergeTest {
    private fun apply(old: String, new: String): String {
        val result = StringBuilder(old)
        for (edit in lineEdits(old, new).asReversed()) result.replace(edit.start, edit.end, edit.text)
        return result.toString()
    }

    /** Where the | in [old] ends up in [new]. */
    private fun cursor(old: String, new: String): String {
        val offset = offsetAfter(old.indexOf('|'), lineEdits(old.replace("|", ""), new))
        return new.substring(0, offset) + "|" + new.substring(offset)
    }

    @Test
    fun theCursorStaysWithItsWords() {
        assertEquals("zero\none\nt|wo\nthree", cursor("one\nt|wo", "zero\none\ntwo\nthree"))
        assertEquals("zero\n|one", cursor("|one", "zero\none"))
        assertEquals("one|\ntwo", cursor("one|", "one\ntwo"))
        assertEquals("ONE\ntwo|", cursor("one\ntwo|", "ONE\ntwo"))
        assertEquals("two|", cursor("one\ntwo|", "two"))
        assertEquals("one\n\nt|wo", cursor("one\nt|wo", "one\n\ntwo"))
    }

    @Test
    fun aCursorInAChangedLineStaysInIt() {
        assertEquals("one\nT|WO\nthree", cursor("one\nt|wo\nthree", "one\nTWO\nthree"))
        assertEquals("one\n|three", cursor("one\nlo|ng\nthree", "one\nthree"))
    }

    @Test
    fun onlyLinesThatDifferAreReplaced() {
        assertEquals(
            listOf(TextEdit(0, 1, "A"), TextEdit(4, 5, "C")),
            lineEdits("a\nb\nc", "A\nb\nC"),
        )
    }

    @Test
    fun anyTextBecomesAnyOther() {
        var last = listOf("")
        val texts = mutableListOf("")
        repeat(4) {
            last = last.flatMap { text -> listOf("a", "b", "\n").map { text + it } }
            texts += last
        }
        for (old in texts) for (new in texts) assertEquals(new, apply(old, new))
    }

    @Test
    fun aVeryLargeDifferenceIsReplacedWhole() {
        val old = (0 until 1500).joinToString("\n") { "old $it" } + "\nsame"
        val new = (0 until 1500).joinToString("\n") { "new $it" } + "\nsame"
        assertEquals(1, lineEdits(old, new).size)
        assertEquals(new, apply(old, new))
    }
}
