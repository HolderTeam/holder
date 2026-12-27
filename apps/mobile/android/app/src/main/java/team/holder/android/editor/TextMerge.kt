package team.holder.android.editor

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.ui.text.TextRange

/** Characters [start, end) of the old text become [text]. [atEnd]: lines added after the last one. */
internal data class TextEdit(val start: Int, val end: Int, val text: String, val atEnd: Boolean = false)

/** Over this many cells the table takes too much memory, and everything between the first and last
 * difference is replaced instead. */
private const val MAX_TABLE_CELLS = 1_000_000L

/** The changes that turn [old] into [new], first to last, keeping as many whole lines as possible. */
internal fun lineEdits(old: String, new: String): List<TextEdit> {
    val before = old.split("\n")
    val after = new.split("\n")
    var first = 0
    while (first < before.size && first < after.size && before[first] == after[first]) first++
    var oldEnd = before.size
    var newEnd = after.size
    while (oldEnd > first && newEnd > first && before[oldEnd - 1] == after[newEnd - 1]) {
        oldEnd--
        newEnd--
    }
    val rows = oldEnd - first
    val columns = newEnd - first
    if (rows == 0 && columns == 0) return emptyList()

    // Where each line starts.
    val starts = IntArray(before.size)
    for (i in 1 until before.size) starts[i] = starts[i - 1] + before[i - 1].length + 1
    fun edit(fromRow: Int, toRow: Int, fromColumn: Int, toColumn: Int): TextEdit {
        val from = first + fromRow
        val to = first + toRow
        val lines = after.subList(first + fromColumn, first + toColumn).joinToString("\n")
        return when {
            from == before.size -> TextEdit(old.length, old.length, "\n$lines", atEnd = true)
            from == to -> TextEdit(starts[from], starts[from], "$lines\n")
            // The last line has no newline of its own, so the one before it goes.
            fromColumn == toColumn && to == before.size -> TextEdit(starts[from] - 1, old.length, "")
            fromColumn == toColumn -> TextEdit(starts[from], starts[to], "")
            else -> TextEdit(starts[from], if (to == before.size) old.length else starts[to] - 1, lines)
        }
    }
    if (rows == 0 || columns == 0 || (rows + 1L) * (columns + 1L) > MAX_TABLE_CELLS) {
        return listOf(edit(0, rows, 0, columns))
    }

    // kept[row][column]: the most lines that can be kept from there on.
    val kept = Array(rows + 1) { IntArray(columns + 1) }
    fun same(row: Int, column: Int) = before[first + row] == after[first + column]
    for (row in rows - 1 downTo 0) {
        for (column in columns - 1 downTo 0) {
            kept[row][column] =
                if (same(row, column)) kept[row + 1][column + 1] + 1 else maxOf(kept[row + 1][column], kept[row][column + 1])
        }
    }
    val edits = mutableListOf<TextEdit>()
    var row = 0
    var column = 0
    while (row < rows || column < columns) {
        if (row < rows && column < columns && same(row, column)) {
            row++
            column++
            continue
        }
        val fromRow = row
        val fromColumn = column
        while ((row < rows || column < columns) && !(row < rows && column < columns && same(row, column))) {
            if (column == columns || (row < rows && kept[row + 1][column] >= kept[row][column + 1])) row++ else column++
        }
        edits += edit(fromRow, row, fromColumn, column)
    }
    return edits
}

/** Where a cursor at [offset] belongs after [edits]: still beside the same words, if they're there. */
internal fun offsetAfter(offset: Int, edits: List<TextEdit>): Int {
    var moved = 0
    for (edit in edits) {
        // Lines added after the last one go after a cursor at its end; others go above the cursor's line.
        if (edit.start > offset || (edit.atEnd && edit.start == offset)) break
        if (offset < edit.end) return edit.start + moved + minOf(offset - edit.start, edit.text.length)
        moved += edit.text.length - (edit.end - edit.start)
    }
    return offset + moved
}

/** Changes the text to [merged] by the lines that differ, leaving the cursor beside the same words.
 * One step to undo. */
@OptIn(ExperimentalFoundationApi::class)
internal fun TextFieldState.mergeIn(merged: String) {
    val edits = lineEdits(text.toString(), merged)
    if (edits.isEmpty()) return
    val cursor = TextRange(offsetAfter(selection.start, edits), offsetAfter(selection.end, edits))
    edit {
        // Backwards, so an edit doesn't move the ones still to make.
        for (edit in edits.asReversed()) replace(edit.start, edit.end, edit.text)
        selection = cursor
    }
}
