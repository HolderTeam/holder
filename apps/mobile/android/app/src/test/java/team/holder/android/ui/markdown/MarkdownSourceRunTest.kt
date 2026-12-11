package team.holder.android.ui.markdown

import org.commonmark.node.FencedCodeBlock
import org.commonmark.node.IndentedCodeBlock
import org.commonmark.parser.IncludeSourceSpans
import org.commonmark.parser.Parser
import org.junit.Assert.assertEquals
import org.junit.Test

class MarkdownSourceRunTest {
    private val parser = Parser.builder().includeSourceSpans(IncludeSourceSpans.BLOCKS).build()

    @Test
    fun fenceMapsLineBoundariesAndSkipsTrailingBlankLines() {
        val source = "  ```kotlin\r\n  first\r\n\r\n second\r\n\r\n  ```"
        val block = parser.parse(source).firstChild as FencedCodeBlock
        val displayed = block.literal.trimEnd('\n')
        val runs = codeSourceRuns(block, source, displayed)

        assertEquals("first\n\nsecond", displayed)
        assertEquals(
            listOf(
                SourceRun(0..5, source.indexOf("first")),
                SourceRun(6..6, source.indexOf("\r\n\r\n") + 2),
                SourceRun(7..13, source.indexOf("second")),
            ),
            runs,
        )
        assertEquals(source.indexOf("second") + "second".length, runs.last().sourceOffsetAt(displayed.length))
    }

    @Test
    fun nestedIndentMapsRemainingTabSpacesToTheTabAndCodeToItsOwnSource() {
        val source = "- item\n\n\t\tfoo\n\n      bar\n"
        val block = parser.parse(source).firstChild.firstChild.lastChild as IndentedCodeBlock
        val displayed = block.literal.trimEnd('\n')
        val runs = codeSourceRuns(block, source, displayed)

        assertEquals("  foo\n\nbar", displayed)
        assertEquals(
            listOf(
                SourceRun(0..1, source.lastIndexOf('\t'), advancesInSource = false),
                SourceRun(2..5, source.indexOf("foo")),
                SourceRun(6..6, source.indexOf("\n\n", source.indexOf("foo")) + 1),
                SourceRun(7..10, source.indexOf("bar")),
            ),
            runs,
        )
        assertEquals(source.lastIndexOf('\t'), runs.first().sourceOffsetAt(1))
    }
}
