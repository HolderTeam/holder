package team.holder.android.ui.markdown

import androidx.compose.ui.text.TextRange

/** The two list kinds the editor's toolbar can turn lines into. */
internal enum class ListKind(val marker: String) {
    Bullet("- "),
    Todo("- [ ] "),
}

/** Leading indent, then any list marker already on the line: todo, bullet or numbered. */
private val LIST_PREFIX = Regex("""^([ \t]*)(- \[[ xX]\] |[-*+] |\d+[.)] )?""")

private fun kindOf(marker: String): ListKind? = when {
    marker.isEmpty() -> null
    marker.startsWith("- [") -> ListKind.Todo
    marker[0].isDigit() -> null
    else -> ListKind.Bullet
}

/** Replace the text from [start] to [end] with [replacement], then select [selection]. */
internal data class LineEdit(val start: Int, val end: Int, val replacement: String, val selection: TextRange)

/**
 * Turn the lines under [selection] into a [kind] list, or back into plain lines when they all
 * already are one. Lines of another list kind switch over; blank lines in a selection of
 * several lines are left alone. A cursor at the start of a line ends up after the new marker.
 */
internal fun toggleListLines(text: CharSequence, selection: TextRange, kind: ListKind): LineEdit {
    val selStart = selection.min
    val selEnd = selection.max
    val blockStart = (if (selStart == 0) -1 else text.lastIndexOf('\n', selStart - 1)) + 1
    // A selection ending just after a newline doesn't take in the next line.
    val endAnchor = if (selEnd > selStart && text[selEnd - 1] == '\n') selEnd - 1 else selEnd
    val blockEnd = text.indexOf('\n', endAnchor).let { if (it == -1) text.length else it }
    val lines = text.substring(blockStart, blockEnd).split('\n')
    val skip = lines.map { lines.size > 1 && it.isBlank() }
    val prefixes = lines.map { LIST_PREFIX.find(it)!! }
    val removing = lines.indices.filterNot { skip[it] }.all { kindOf(prefixes[it].groupValues[2]) == kind }

    val out = StringBuilder()
    var oldLineStart = blockStart
    var newSelStart = selStart
    var newSelEnd = selEnd
    var shift = 0
    for ((i, line) in lines.withIndex()) {
        val indent = prefixes[i].groupValues[1].length
        val oldMarker = prefixes[i].groupValues[2]
        val newMarker = when {
            skip[i] -> oldMarker
            removing -> ""
            kindOf(oldMarker) == kind -> oldMarker
            else -> kind.marker
        }
        val markerStart = oldLineStart + indent
        val markerEnd = markerStart + oldMarker.length
        fun map(p: Int): Int = when {
            p < oldLineStart || p > oldLineStart + line.length -> p
            p < markerStart -> p + shift
            p <= markerEnd -> markerStart + shift + newMarker.length
            else -> p + shift + newMarker.length - oldMarker.length
        }
        if (selStart in oldLineStart..oldLineStart + line.length) newSelStart = map(selStart)
        if (selEnd in oldLineStart..oldLineStart + line.length) newSelEnd = map(selEnd)
        out.append(line, 0, indent).append(newMarker).append(line, indent + oldMarker.length, line.length)
        if (i < lines.lastIndex) out.append('\n')
        shift += newMarker.length - oldMarker.length
        oldLineStart += line.length + 1
    }
    return LineEdit(blockStart, blockEnd, out.toString(), TextRange(newSelStart, newSelEnd))
}

/**
 * [text] with the to-do box whose `[` is at [offset] ticked or unticked, or null when there is
 * no box there (the card changed under the tap).
 */
internal fun toggleTaskAt(text: String, offset: Int): String? {
    if (offset < 0 || offset + 2 >= text.length || text[offset] != '[' || text[offset + 2] != ']') return null
    val mark = when (text[offset + 1]) {
        ' ' -> 'x'
        'x', 'X' -> ' '
        else -> return null
    }
    return text.substring(0, offset + 1) + mark + text.substring(offset + 2)
}

/**
 * Ticks the box a tap found at [offsetInDrawn] in the text as last drawn ([drawnLength] long)
 * in [latest], the body with every tick so far, drawn or not. Two quick taps can both land
 * before a redraw; starting from [latest] keeps the first. A tick never changes the length,
 * so offsets measured in an earlier drawing still hold.
 */
internal fun toggleTaskInLatest(latest: String, drawnLength: Int, offsetInDrawn: Int): String? =
    toggleTaskAt(latest, offsetInDrawn + latest.length - drawnLength)
