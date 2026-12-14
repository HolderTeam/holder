package team.holder.android.language

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Test

class TranslateLinesTest {
    private fun upper(text: String) = runBlocking {
        val seen = mutableListOf<String>()
        val result = translateLines(text) { line -> seen += line; line.uppercase() }
        result to seen
    }

    @Test
    fun keepsLineBreaksBlankLinesAndIndentation() {
        val (result, seen) = upper("Titre\r\n\r\n  - un\n\tdeux  \nfin")
        assertEquals("TITRE\r\n\r\n  - UN\n\tDEUX\nFIN", result)
        assertEquals(listOf("Titre", "- un", "deux", "fin"), seen)
    }

    @Test
    fun keepsATrailingLineBreakAndSkipsEmptyText() {
        assertEquals("A\n" to listOf("a"), upper("a\n"))
        assertEquals("" to emptyList<String>(), upper(""))
        assertEquals("  \n" to emptyList<String>(), upper("  \n"))
    }

    @Test
    fun treatsABareCarriageReturnAsALineBreak() {
        val (result, seen) = upper("Titre\r  - un\r\rfin\r")
        assertEquals("TITRE\r  - UN\r\rFIN\r", result)
        assertEquals(listOf("Titre", "- un", "fin"), seen)
    }

    @Test
    fun linesWithEndingsJoinBackToTheOriginal() {
        for (text in listOf("", "a", "a\n", "a\r\nb\rc\n", "\r\r\n\n", "a\r\n")) {
            assertEquals(text, linesWithEndings(text).joinToString("") { (line, ending) -> line + ending })
        }
        assertEquals(listOf("a" to "\r", "b" to "\r\n", "" to ""), linesWithEndings("a\rb\r\n"))
    }
}
