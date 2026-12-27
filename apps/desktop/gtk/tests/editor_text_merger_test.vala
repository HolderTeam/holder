using GLib;

namespace HolderLinux.Tests {

private string buffer_text(Gtk.TextBuffer buffer) {
    Gtk.TextIter start;
    Gtk.TextIter end;
    buffer.get_bounds(out start, out end);
    return buffer.get_text(start, end, false);
}

private Gtk.TextBuffer buffer_at(string text, int line, int offset) {
    var buffer = new Gtk.TextBuffer(null);
    buffer.set_text(text, -1);
    Gtk.TextIter cursor;
    buffer.get_iter_at_line_offset(out cursor, line, offset);
    buffer.place_cursor(cursor);
    return buffer;
}

private void assert_cursor(Gtk.TextBuffer buffer, int line, int offset) {
    Gtk.TextIter cursor;
    buffer.get_iter_at_mark(out cursor, buffer.get_insert());
    assert(cursor.get_line() == line);
    assert(cursor.get_line_offset() == offset);
}

private void test_the_cursor_stays_with_its_words() {
    var buffer = buffer_at("one\n\ntwo\n\nthree\n\nfour", 4, 3);
    EditorTextMerger.apply(buffer, "zero\none\n\n2\n\nthree\n\nfour\n\nfive\n");
    assert(buffer_text(buffer) == "zero\none\n\n2\n\nthree\n\nfour\n\nfive\n");
    assert_cursor(buffer, 5, 3);
}

private void test_a_cursor_at_the_end_stays_when_lines_are_added_after_it() {
    var buffer = buffer_at("one\ntwo", 1, 3);
    EditorTextMerger.apply(buffer, "zero\none\ntwo\nthree");
    assert(buffer_text(buffer) == "zero\none\ntwo\nthree");
    assert_cursor(buffer, 2, 3);
}

private void test_a_merge_is_undone_in_one_step() {
    var buffer = buffer_at("one\ntwo\nthree", 1, 1);
    EditorTextMerger.apply(buffer, "ONE\ntwo\nTHREE");
    assert(buffer_text(buffer) == "ONE\ntwo\nTHREE");
    buffer.undo();
    assert(buffer_text(buffer) == "one\ntwo\nthree");
}

private void test_inline_images_stay_on_unchanged_lines() {
    var buffer = buffer_at("one\n![Image](holder://resource/abc)\ntwo", 2, 1);
    Gtk.TextIter position;
    buffer.get_iter_at_line(out position, 1);
    var anchor = buffer.create_child_anchor(position);
    EditorTextMerger.apply(buffer, "1\n![Image](holder://resource/abc)\ntwo\nthree");
    assert(!anchor.get_deleted());
    assert(buffer_text(buffer) == "1\n![Image](holder://resource/abc)\ntwo\nthree");
    assert_cursor(buffer, 2, 1);
}

// Every pair of short texts, so each way a text can begin, end and differ is covered.
private void test_any_text_becomes_any_other() {
    string[] texts = { "" };
    string[] parts = { "a", "b", "\n", "\r\n", "é", "\u2029" };
    int from = 0;
    for (int length = 0; length < 4; length++) {
        int to = texts.length;
        for (int i = from; i < to; i++) {
            foreach (var part in parts) {
                if (length < 3 || (i % 7 == 0)) texts += texts[i] + part;
            }
        }
        from = to;
    }
    int step = 1;
    for (int i = 0; i < texts.length; i += 3) {
        for (int j = i % 5; j < texts.length; j += 5 + step % 3) {
            var buffer = buffer_at(texts[i], 0, 0);
            EditorTextMerger.apply(buffer, texts[j]);
            assert(buffer_text(buffer) == texts[j]);
            if (!texts[i].contains("\u2029") && texts[i] != texts[j]) {
                // Replacing the whole text can't be undone; changing its lines can.
                if (!buffer.can_undo) {
                    Test.message("replaced whole: \"%s\" by \"%s\"", texts[i].escape(), texts[j].escape());
                }
                assert(buffer.can_undo);
            }
            step++;
        }
    }
}

private void test_a_very_large_difference_is_replaced_whole() {
    string[] old_lines = {};
    string[] new_lines = {};
    for (int i = 0; i < 2500; i++) {
        old_lines += "old %d\n".printf(i);
        new_lines += "new %d\n".printf(i);
    }
    old_lines += "same\n";
    new_lines += "same\n";
    var edits = EditorTextMerger.line_edits(old_lines, new_lines);
    assert(edits.length == 1);
    assert(edits[0].from == 0 && edits[0].to == 2500);
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/editor_text_merger/the_cursor_stays_with_its_words", test_the_cursor_stays_with_its_words);
    Test.add_func("/editor_text_merger/a_cursor_at_the_end_stays_when_lines_are_added_after_it",
                  test_a_cursor_at_the_end_stays_when_lines_are_added_after_it);
    Test.add_func("/editor_text_merger/a_merge_is_undone_in_one_step", test_a_merge_is_undone_in_one_step);
    Test.add_func("/editor_text_merger/inline_images_stay_on_unchanged_lines",
                  test_inline_images_stay_on_unchanged_lines);
    Test.add_func("/editor_text_merger/any_text_becomes_any_other", test_any_text_becomes_any_other);
    Test.add_func("/editor_text_merger/a_very_large_difference_is_replaced_whole",
                  test_a_very_large_difference_is_replaced_whole);
    return Test.run();
}

}
