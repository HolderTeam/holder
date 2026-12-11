package team.holder.android.ui.markdown

import org.commonmark.node.FencedCodeBlock
import org.commonmark.node.Node

/** A range of displayed caret positions and the source position of the first caret. */
internal data class SourceRun(
    val visibleRange: IntRange,
    val sourceStart: Int,
    val advancesInSource: Boolean = true,
) {
    fun sourceOffsetAt(visibleOffset: Int): Int =
        if (advancesInSource) sourceStart + (visibleOffset - visibleRange.first) else sourceStart
}

internal fun codeSourceRuns(node: Node, source: String, displayed: String): List<SourceRun> {
    if (displayed.isEmpty()) return emptyList()
    var sourceStart = node.sourceSpans.firstOrNull()?.inputIndex ?: return emptyList()
    if (node is FencedCodeBlock) sourceStart = source.nextLineStart(source.lineEnd(sourceStart))

    return buildList {
        var visibleStart = 0
        for (line in displayed.lineSequence()) {
            val sourceEnd = source.lineEnd(sourceStart)
            // CommonMark strips container markers and indentation from the start of a line.
            // Match from the end so the positions come from the retained text on this line.
            val visibleEnd = visibleStart + line.length
            var suffixLength = 0
            while (suffixLength < line.length && suffixLength < sourceEnd - sourceStart) {
                val raw = source[sourceEnd - suffixLength - 1]
                val parsed = if (raw == '\u0000') '\uFFFD' else raw
                if (line[line.lastIndex - suffixLength] != parsed) break
                suffixLength++
            }
            val visibleSuffixStart = visibleEnd - suffixLength
            val sourceSuffixStart = sourceEnd - suffixLength
            // A partially consumed indentation tab can leave displayed spaces that all
            // came from one source character.
            if (visibleSuffixStart > visibleStart && sourceSuffixStart > sourceStart &&
                source[sourceSuffixStart - 1] == '\t' && line.take(line.length - suffixLength).all { it == ' ' }
            ) {
                add(SourceRun(visibleStart until visibleSuffixStart, sourceSuffixStart - 1, advancesInSource = false))
            }
            add(SourceRun(visibleSuffixStart..visibleEnd, sourceSuffixStart))
            visibleStart = visibleEnd + 1
            sourceStart = source.nextLineStart(sourceEnd)
        }
    }
}

private fun String.lineEnd(start: Int): Int {
    var end = start
    while (end < length && this[end] != '\r' && this[end] != '\n') end++
    return end
}

private fun String.nextLineStart(end: Int): Int = when {
    end == length -> end
    this[end] == '\r' && getOrNull(end + 1) == '\n' -> end + 2
    else -> end + 1
}
