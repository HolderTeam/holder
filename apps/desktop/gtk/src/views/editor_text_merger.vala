namespace HolderLinux {

// Turns the editor's text into a merged version of it by changing only the lines that differ, so the
// cursor, the selection and the scroll position stay with the words around them, and it can be undone.
internal class EditorTextMerger : Object {
    // A table over this size takes too long to fill, so everything between the first and last
    // difference is replaced instead.
    private const int64 MAX_TABLE_CELLS = 4000000;

    // Lines [from, to) of the old text become lines [new_from, new_to) of the new one.
    internal struct Edit {
        public int from;
        public int to;
        public int new_from;
        public int new_to;
    }

    public static void apply(Gtk.TextBuffer buffer, string merged) {
        var current = buffer_text(buffer);
        if (current == merged) {
            return;
        }
        var old_lines = lines_of(current);
        var new_lines = lines_of(merged);
        // GTK also ends a line at a few characters other than a newline; then its lines aren't these.
        if (buffer.get_line_count() == old_lines.length) {
            var edits = line_edits(old_lines, new_lines);
            buffer.begin_user_action();
            // Backwards, so an edit doesn't move the lines still to change.
            for (int i = edits.length - 1; i >= 0; i--) {
                replace_lines(buffer, edits[i], string.joinv("\n", new_lines[edits[i].new_from:edits[i].new_to]));
            }
            buffer.end_user_action();
        }
        if (buffer_text(buffer) != merged) {
            buffer.set_text(merged, -1);
        }
    }

    // The changes that turn old_lines into new_lines, keeping as many lines as possible.
    internal static Edit[] line_edits(string[] old_lines, string[] new_lines) {
        int start = 0;
        int old_end = old_lines.length;
        int new_end = new_lines.length;
        while (start < old_end && start < new_end && old_lines[start] == new_lines[start]) {
            start++;
        }
        while (old_end > start && new_end > start && old_lines[old_end - 1] == new_lines[new_end - 1]) {
            old_end--;
            new_end--;
        }
        Edit[] edits = {};
        int rows = old_end - start;
        int columns = new_end - start;
        if (rows == 0 || columns == 0 || (int64) (rows + 1) * (columns + 1) > MAX_TABLE_CELLS) {
            if (rows > 0 || columns > 0) {
                edits += Edit() { from = start, to = old_end, new_from = start, new_to = new_end };
            }
            return edits;
        }

        // kept[i, j]: the most lines that can be kept from old line i and new line j on.
        var kept = new int[rows + 1, columns + 1];
        for (int i = rows - 1; i >= 0; i--) {
            for (int j = columns - 1; j >= 0; j--) {
                kept[i, j] = old_lines[start + i] == new_lines[start + j]
                    ? kept[i + 1, j + 1] + 1
                    : int.max(kept[i + 1, j], kept[i, j + 1]);
            }
        }
        int row = 0;
        int column = 0;
        while (row < rows || column < columns) {
            if (row < rows && column < columns && old_lines[start + row] == new_lines[start + column]) {
                row++;
                column++;
                continue;
            }
            int from = row;
            int new_from = column;
            while ((row < rows || column < columns)
                   && !(row < rows && column < columns
                        && old_lines[start + row] == new_lines[start + column])) {
                if (column >= columns || (row < rows && kept[row + 1, column] >= kept[row, column + 1])) {
                    row++;
                } else {
                    column++;
                }
            }
            edits += Edit() {
                from = start + from, to = start + row, new_from = start + new_from, new_to = start + column
            };
        }
        return edits;
    }

    private static string[] lines_of(string text) {
        // Splitting an empty text gives no lines, but it is one empty line.
        return text.length == 0 ? new string[] { "" } : text.split("\n");
    }

    private static void replace_lines(Gtk.TextBuffer buffer, Edit edit, string added) {
        Gtk.TextIter start;
        Gtk.TextIter end;
        bool at_end = edit.to >= buffer.get_line_count();
        if (at_end) {
            buffer.get_end_iter(out end);
        } else {
            buffer.get_iter_at_line(out end, edit.to);
        }
        if (edit.from >= buffer.get_line_count()) {
            append_lines(buffer, added);
            return;
        }
        buffer.get_iter_at_line(out start, edit.from);
        if (edit.from == edit.to) {
            buffer.insert(ref start, added + "\n", -1);
            return;
        }
        if (edit.new_from == edit.new_to) {
            // The last line has no newline of its own, so take the one before it.
            if (at_end) {
                start.backward_char();
            }
            buffer.delete(ref start, ref end);
            return;
        }
        if (!at_end) {
            end.backward_char();
        }
        buffer.delete(ref start, ref end);
        buffer.insert(ref start, added, -1);
    }

    // Text put where the cursor is pushes it along, so a cursor at the end is put back.
    private static void append_lines(Gtk.TextBuffer buffer, string added) {
        Gtk.TextIter end;
        Gtk.TextIter cursor;
        Gtk.TextIter bound;
        buffer.get_end_iter(out end);
        buffer.get_iter_at_mark(out cursor, buffer.get_insert());
        buffer.get_iter_at_mark(out bound, buffer.get_selection_bound());
        int cursor_offset = cursor.get_offset();
        int bound_offset = bound.get_offset();
        buffer.insert(ref end, "\n" + added, -1);
        buffer.get_iter_at_offset(out cursor, cursor_offset);
        buffer.get_iter_at_offset(out bound, bound_offset);
        buffer.select_range(cursor, bound);
    }

    private static string buffer_text(Gtk.TextBuffer buffer) {
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        return buffer.get_text(start, end, false);
    }
}

}
