using GLib;

namespace HolderLinuxTests {


// A workspace recording every signal it raises.
private class RecordingWorkspace : WorkspaceFixture {
    public Gee.ArrayList<string> events = new Gee.ArrayList<string>();
    public Gee.ArrayList<Gtk.TextMark> dropped_marks = new Gee.ArrayList<Gtk.TextMark>();

    public RecordingWorkspace() {
        base();
        var w = workspace;
        w.refresh_requested.connect(() => { events.add("refresh"); });
        w.new_project_requested.connect(() => { events.add("new_project"); });
        w.new_card_requested.connect(() => { events.add("new_card"); });
        w.explorer_panel_toggled.connect((visible) => { events.add("explorer|" + visible.to_string()); });
        w.ai_panel_toggled.connect((visible) => { events.add("ai|" + visible.to_string()); });
        w.asset_preview_toggled.connect((visible) => { events.add("asset_preview|" + visible.to_string()); });
        w.troubleshooting_requested.connect(() => { events.add("troubleshooting"); });
        w.search_activated.connect(() => { events.add("search_activated"); });
        w.search_changed.connect(() => { events.add("search_changed"); });
        w.search_cleared.connect(() => { events.add("search_cleared"); });
        w.search_focus_results_requested.connect(() => { events.add("search_focus_results"); });
        w.search_result_activated.connect((position) => { events.add("search_result|%u".printf(position)); });
        w.find_next_requested.connect(() => { events.add("find_next"); });
        w.replace_requested.connect(() => { events.add("replace"); });
        w.replace_all_requested.connect(() => { events.add("replace_all"); });
        w.file_dropped.connect((file, mark) => {
            events.add("file_dropped|" + (file.get_basename() ?? ""));
            dropped_marks.add(mark);
        });
    }

    public Gtk.Button tooltip(string text) {
        return av_button_with_tooltip(workspace.widget, text);
    }

    public Gtk.ToggleButton toggle(string text) {
        return (Gtk.ToggleButton) tooltip(text);
    }

    public Gtk.Revealer find_bar() {
        var entry = find_entry();
        return (Gtk.Revealer) (!) entry.get_ancestor(typeof(Gtk.Revealer));
    }

    public Gtk.Entry find_entry() {
        return entry_with_placeholder("Search text");
    }

    public Gtk.Entry replace_entry() {
        return entry_with_placeholder("Replacement text");
    }

    private Gtk.Entry entry_with_placeholder(string placeholder) {
        foreach (var widget in av_descendants(workspace.widget)) {
            var entry = widget as Gtk.Entry;
            if (entry != null && ((!) entry).get_placeholder_text() == placeholder) {
                return (!) entry;
            }
        }
        assert_not_reached();
    }

    public void set_text_and_select(string text, int start, int end) {
        workspace.editor_buffer.set_text(text, -1);
        Gtk.TextIter a;
        Gtk.TextIter b;
        workspace.editor_buffer.get_iter_at_offset(out a, start);
        workspace.editor_buffer.get_iter_at_offset(out b, end);
        workspace.editor_buffer.select_range(a, b);
    }

    public void set_text_with_cursor(string text, int offset) {
        set_text_and_select(text, offset, offset);
    }

    public bool key(uint keyval, Gdk.ModifierType state = 0) {
        return av_press(workspace.editor_view, keyval, state);
    }

    public string selection() {
        Gtk.TextIter a;
        Gtk.TextIter b;
        workspace.editor_buffer.get_selection_bounds(out a, out b);
        return workspace.editor_buffer.get_text(a, b, false);
    }

    public int cursor_offset() {
        Gtk.TextIter cursor;
        workspace.editor_buffer.get_iter_at_mark(out cursor, workspace.editor_buffer.get_insert());
        return cursor.get_offset();
    }

    // Editor view coordinates of the middle of the character at this offset.
    public void point_at(int offset, out double x, out double y) {
        Gtk.TextIter iter;
        workspace.editor_buffer.get_iter_at_offset(out iter, offset);
        Gdk.Rectangle location;
        workspace.editor_view.get_iter_location(iter, out location);
        int wx;
        int wy;
        workspace.editor_view.buffer_to_window_coords(
            Gtk.TextWindowType.WIDGET,
            location.x + location.width / 2,
            location.y + location.height / 2,
            out wx,
            out wy
        );
        x = wx;
        y = wy;
    }
}

private void test_the_header_buttons_raise_their_requests() {
    var f = new RecordingWorkspace();

    f.tooltip("Refresh projects and cards").clicked();
    f.tooltip("Create a new project").clicked();
    f.tooltip("Create a new card").clicked();
    f.toggle("Toggle explorer panel").set_active(false);
    f.toggle("Toggle Intelligence panel").set_active(true);
    f.toggle("Toggle Asset Preview").set_active(true);

    string[] expected = {
        "refresh", "new_project", "new_card", "explorer|false", "ai|true", "asset_preview|true"
    };
    assert(f.events.size == expected.length);
    for (int i = 0; i < expected.length; i++) {
        assert(f.events[i] == expected[i]);
    }
    f.destroy();
}

private int narrowest(Gtk.Widget widget) {
    int width;
    widget.measure(Gtk.Orientation.HORIZONTAL, -1, out width, null, null, null);
    return width;
}

private void test_a_long_title_does_not_widen_the_window() {
    var f = new RecordingWorkspace();
    f.workspace.set_window_title_text("Short");
    var before = narrowest(f.workspace.widget);
    var title = string.nfill(300, 'm');
    f.workspace.set_window_title_text(title);
    assert(narrowest(f.workspace.widget) <= before);
    // The whole title is still there to be read.
    assert(((!) av_find_label(f.workspace.widget, title)).get_tooltip_text() == title);
    f.destroy();
}

private void test_the_search_and_editor_toggles_hide_their_parts() {
    var f = new RecordingWorkspace();
    var search_row = (!) f.workspace.search_entry.get_parent();

    assert(search_row.get_visible());
    f.toggle("Toggle search panel").set_active(false);
    assert(!search_row.get_visible());
    f.toggle("Toggle search panel").set_active(true);
    assert(search_row.get_visible());

    f.toggle("Toggle card editor").set_active(false);
    assert(!f.workspace.content_stack.get_visible());
    f.toggle("Toggle card editor").set_active(true);
    assert(f.workspace.content_stack.get_visible());
    f.destroy();
}

private void test_an_app_message_offers_troubleshooting() {
    var f = new RecordingWorkspace();
    var debug_button = av_button_with_label(f.workspace.widget, "Troubleshooting");
    var revealer = (Gtk.Revealer) (!) debug_button.get_ancestor(typeof(Gtk.Revealer));

    f.workspace.set_app_message("Cannot reach the daemon");
    assert(av_find_label(f.workspace.widget, "Cannot reach the daemon") != null);
    assert(debug_button.get_visible());
    assert(revealer.get_reveal_child());
    debug_button.clicked();
    assert(f.events.contains("troubleshooting"));

    f.workspace.set_app_message("  ");
    assert(!debug_button.get_visible());
    assert(!revealer.get_reveal_child());
    f.workspace.set_app_message(null);
    assert(!revealer.get_reveal_child());
    f.destroy();
}

private void test_the_search_entry_raises_its_requests() {
    var f = new RecordingWorkspace();
    var entry = f.workspace.search_entry;

    entry.activate();
    entry.search_changed();
    assert(av_press(entry, Gdk.Key.Down));
    assert(!av_press(entry, Gdk.Key.Up));
    f.tooltip("Clear search").clicked();

    assert(f.events.size == 4);
    assert(f.events[0] == "search_activated");
    assert(f.events[1] == "search_changed");
    assert(f.events[2] == "search_focus_results");
    assert(f.events[3] == "search_cleared");
    f.destroy();
}

private string ws_colour(GtkSource.Buffer buffer, string text) {
    Gtk.TextIter start;
    Gtk.TextIter end;
    buffer.get_bounds(out start, out end);
    Gtk.TextIter found;
    Gtk.TextIter found_end;
    assert(start.forward_search(text, 0, out found, out found_end, null));
    // The last one with a colour is what shows.
    string? shown = null;
    foreach (var tag in found.get_tags()) if (tag.foreground_set) shown = tag.foreground_rgba.to_string();
    return shown ?? "";
}

private void test_code_blocks_are_coloured_by_their_language() {
    HolderLinux.CodeBlockColours.wait_ms = 1;
    var f = new RecordingWorkspace();
    f.present();
    var buffer = f.workspace.editor_buffer;
    buffer.style_scheme = GtkSource.StyleSchemeManager.get_default().get_scheme("Adwaita");
    // The quote, the bracket and the backticks inside would run on past the block's end.
    f.workspace.set_editor_state("# Title\n\n```python\ndef greet():\n    return 'hello' + (1 # note\n```\n\n" +
                                 "after\n\n```sh\necho \"open\n```\n\nlast\n\n```nonsense\nsame\n```\n", true);
    assert(wait_for_condition(() => ws_colour(buffer, "def") != ws_colour(buffer, "same")));
    assert(ws_colour(buffer, "def") != ws_colour(buffer, "'hello'"));
    assert(ws_colour(buffer, "# note") != ws_colour(buffer, "'hello'"));
    assert(wait_for_condition(() => ws_colour(buffer, "echo") != ws_colour(buffer, "same")));
    assert(ws_colour(buffer, "after") == "" && ws_colour(buffer, "last") == "");

    // Typing in a block, and changing its language.
    var of_text = ws_colour(buffer, "'hello'");
    Gtk.TextIter at;
    buffer.get_iter_at_line(out at, 3);
    buffer.insert(ref at, "x = 'new'\n", -1);
    assert(wait_for_condition(() => ws_colour(buffer, "'new'") == of_text));
    f.workspace.set_editor_state("```nonsense\ndef same\n```\n", true);
    assert(wait_for_condition(() => ws_colour(buffer, "def") == ws_colour(buffer, "same")));

    // Pasted text can have other line ends.
    f.workspace.set_editor_state("one\rtwo\xe2\x80\xa9three\n```py\ns = 'text'\n```\nafter 'this'\n", true);
    assert(wait_for_condition(() => ws_colour(buffer, "'text'") == of_text));
    assert(ws_colour(buffer, "three") == "" && ws_colour(buffer, "'this'") == "");

    // Another theme brings its own colours.
    f.workspace.set_editor_state("```py\ns = 'text'\n```\n", true);
    assert(wait_for_condition(() => ws_colour(buffer, "'text'") == of_text));
    buffer.style_scheme = GtkSource.StyleSchemeManager.get_default().get_scheme("Adwaita-dark");
    assert(wait_for_condition(() => ws_colour(buffer, "'text'") != of_text));
    f.workspace.set_editor_state("", true);
    HolderLinux.CodeBlockColours.wait_ms = 30;
    f.destroy();
}

// The colours a line shows, each once. "" is for text without one.
private Gee.HashSet<string> ws_line_colours(GtkSource.Buffer buffer, int line) {
    var colours = new Gee.HashSet<string>();
    Gtk.TextIter at;
    buffer.get_iter_at_line(out at, line);
    while (!at.ends_line()) {
        string? shown = null;
        foreach (var tag in at.get_tags()) if (tag.foreground_set) shown = tag.foreground_rgba.to_string();
        if (!at.get_char().isspace()) colours.add(shown ?? "");
        at.forward_char();
    }
    return colours;
}

private void test_typing_and_long_code_stay_quick() {
    HolderLinux.CodeBlockColours.wait_ms = 1;
    HolderLinux.CodeBlockColours.typing_wait_ms = 600;
    var f = new RecordingWorkspace();
    f.present();
    var buffer = f.workspace.editor_buffer;
    buffer.style_scheme = GtkSource.StyleSchemeManager.get_default().get_scheme("Adwaita");
    f.workspace.set_editor_state("```nonsense\nsame\n```\n```py\n# note\nx = 1\n```\n", true);
    assert(wait_for_condition(() => ws_colour(buffer, "# note") != ws_colour(buffer, "same")));
    var comment = ws_colour(buffer, "# note");

    // Each letter starts the wait again.
    Gtk.TextIter at;
    foreach (var letter in new string[] { "#", "w", "w", "w" }) {
        buffer.get_iter_at_line(out at, 5);
        at.forward_to_line_end();
        buffer.insert(ref at, letter, -1);
        var passed = false;
        Timeout.add(200, () => { passed = true; return Source.REMOVE; });
        assert(wait_for_condition(() => passed));
        if (letter == "w") assert(ws_colour(buffer, "w") != comment);
    }
    assert(wait_for_condition(() => ws_colour(buffer, "w") == comment));

    // Too long a block, and a card with too much code: the rest still gets its colours.
    var line = "value = 'text'\n";
    var most = string.nfill(HolderLinux.CodeBlockColours.MAX_BLOCK_CHARS - 1000, ' ').replace(" ", "#");
    f.workspace.set_editor_state("```py\nlong = 'x'\n#" + most + most + "\n```\n```py\n#" + most + "\n```\n```py\n#a" +
                                 most + "\n```\n```py\nlast = 'x'\n#b" + most + "\n```\n```py\n" + line + "```\n", true);
    // Laying out such long lines takes most of the usual 5 seconds even on a quiet computer.
    assert(wait_for_condition(() => ws_colour(buffer, "'text'") != ws_colour(buffer, "value"), 30000));
    assert(ws_colour(buffer, "'x'") == ws_colour(buffer, "long"));
    assert(ws_colour(buffer, "last") == ws_colour(buffer, "long"));
    f.workspace.set_editor_state("", true);
    HolderLinux.CodeBlockColours.wait_ms = 30;
    HolderLinux.CodeBlockColours.typing_wait_ms = 300;
    f.destroy();
}

// tests/fixtures/code-examples.md is a card with code in many languages. It is good for trying things
// by hand as well: paste it into a card.
private void test_the_example_card_is_coloured() {
    HolderLinux.CodeBlockColours.wait_ms = 1;
    string text;
    try {
        FileUtils.get_contents((!) Environment.get_variable("HOLDER_CODE_EXAMPLES"), out text);
    } catch (FileError e) {
        error("%s", e.message);
    }
    var f = new RecordingWorkspace();
    f.present();
    var buffer = f.workspace.editor_buffer;
    buffer.style_scheme = GtkSource.StyleSchemeManager.get_default().get_scheme("Adwaita");
    f.workspace.set_editor_state(text, true);
    // The last block is the last one to get its colours.
    assert(wait_for_condition(() => ws_colour(buffer, "**bold**") != ws_colour(buffer, "holder/")));

    string[] lines = text.split("\n");
    var in_block = new Gee.HashSet<int>();
    var languages = 0;
    foreach (var block in HolderLinux.CodeBlockColours.find_blocks(lines)) {
        var colours = new Gee.HashSet<string>();
        for (var line = block.first_line; line < block.end_line; line++) {
            in_block.add(line);
            colours.add_all(ws_line_colours(buffer, line));
        }
        Test.message("%s: %d colours", block.word, colours.size);
        if (block.word == "text") {
            assert(colours.size == 1);
        } else {
            languages++;
            assert(colours.size > 1);
        }
    }
    assert(languages == 25);

    // No block changes the headings after it.
    var heading = ws_line_colours(buffer, 0);
    assert(heading.size == 1);
    for (var line = 0; line < lines.length; line++) {
        if (in_block.contains(line) || !lines[line].has_prefix("### ")) continue;
        var colours = ws_line_colours(buffer, line);
        Test.message("%s", lines[line]);
        assert(colours.size == 1 && colours.contains(heading.to_array()[0]));
    }
    f.workspace.set_editor_state("", true);
    HolderLinux.CodeBlockColours.wait_ms = 30;
    f.destroy();
}

private void test_a_closed_card_is_not_coloured() {
    HolderLinux.CodeBlockColours.wait_ms = 1;
    var buffer = new GtkSource.Buffer(null);
    HolderLinux.CodeBlockColours.attach(buffer);
    buffer.set_text("```c\nint a;\n```\n", -1);
    WeakRef gone = WeakRef(buffer);
    buffer = null;
    assert(gone.get() == null);
    // Its timer still runs out.
    var later = false;
    Timeout.add(20, () => { later = true; return Source.REMOVE; });
    assert(wait_for_condition(() => later));
    HolderLinux.CodeBlockColours.wait_ms = 30;
}

private void test_finding_code_blocks_and_their_language() {
    var text = "```python\na\n```\n~~~~ js {x}\n~~~\nb\n~~~~\n```one``` line\n```\nno word\n```\n```c\n```\n```go\nstill typing";
    var blocks = HolderLinux.CodeBlockColours.find_blocks(text.split("\n"));
    assert(blocks.size == 2);
    assert(blocks[0].word == "python" && blocks[0].first_line == 1 && blocks[0].end_line == 2);
    assert(blocks[1].word == "js" && blocks[1].first_line == 4 && blocks[1].end_line == 6);

    string[] words = {
        "python", "python3", "Python", "python3", "py", "python3", "javascript", "js", "bash", "sh", "yml", "yaml",
        "c++", "cpp", "rs", "rust", "C#", "c-sharp", "vala", "vala"
    };
    for (int i = 0; i < words.length; i += 2) {
        var language = HolderLinux.CodeBlockColours.find_language(words[i]);
        Test.message("%s: %s", words[i], language?.id ?? "none");
        assert(language != null && ((!) language).id == words[i + 1]);
    }
    assert(HolderLinux.CodeBlockColours.find_language("nonsense") == null);
}

private HolderLinux.WebLinkDialog ws_web_link_dialog(RecordingWorkspace f) {
    var window = (Adw.Window) (!) f.workspace.widget.get_root();
    var dialog = window.get_visible_dialog() as HolderLinux.WebLinkDialog;
    assert(dialog != null);
    wait_for_dialog_open_frames((!) dialog);
    return (!) dialog;
}

private void test_a_web_link_is_asked_for() {
    var f = new RecordingWorkspace();
    f.present();
    f.workspace.set_card_open(true);
    f.workspace.set_editor_state("", true);
    var button = f.workspace.card_bar.buttons[5];

    // A word is its name, an address is its address.
    f.set_text_and_select("the word here", 4, 8);
    button.clicked();
    var dialog = ws_web_link_dialog(f);
    assert(dialog.name_row.text == "word" && dialog.address_row.text == "");
    assert(!dialog.get_response_enabled("save"));
    dialog.address_row.text = "holder.team";
    assert(dialog.get_response_enabled("save"));
    av_answer(dialog, "save");
    assert(wait_for_condition(() => f.editor_text() == "the [word](https://holder.team) here"));

    f.set_text_and_select("see https://holder.team now", 4, 23);
    button.clicked();
    dialog = ws_web_link_dialog(f);
    assert(dialog.name_row.text == "" && dialog.address_row.text == "https://holder.team");
    dialog.name_row.text = "Holder";
    av_answer(dialog, "save");
    assert(wait_for_condition(() => f.editor_text() == "see [Holder](https://holder.team) now"));

    // In a link, it is that one that changes, and Undo takes it back in one step.
    f.set_text_and_select("see [Holder](https://holder.team) now", 7, 7);
    button.clicked();
    dialog = ws_web_link_dialog(f);
    assert(dialog.heading == "Change Web Link" && dialog.name_row.text == "Holder");
    dialog.address_row.text = "https://example.org";
    av_answer(dialog, "save");
    assert(wait_for_condition(() => f.editor_text() == "see [Holder](https://example.org) now"));
    f.workspace.editor_buffer.undo();
    assert(f.editor_text() == "see [Holder](https://holder.team) now");

    // Cancelled, or with another text there by then, nothing is written.
    button.clicked();
    av_answer(ws_web_link_dialog(f), "cancel");
    assert(f.editor_text() == "see [Holder](https://holder.team) now");
    f.set_text_and_select("one", 3, 3);
    button.clicked();
    dialog = ws_web_link_dialog(f);
    dialog.address_row.text = "holder.team";
    f.workspace.set_editor_state("Another card", true);
    var said = "";
    f.workspace.said.connect((message) => { said = message; });
    av_answer(dialog, "save");
    assert(said.contains("wasn't added"));
    assert(f.editor_text() == "Another card");
    f.destroy();
}

private void test_the_cards_bar_formats_the_text() {
    var f = new RecordingWorkspace();
    var bar = f.workspace.card_bar;
    f.present();
    assert(!bar.get_visible());
    f.workspace.set_editor_state("", true);
    f.workspace.set_card_open(true);
    assert(bar.get_visible());

    // What each does to a selected word.
    string[] results = {
        "**word**", "*word*", "~~word~~", "# word", "[[word]]", "word", "- word", "1. word", "- [ ] word",
        "word", "    word", "> word", "`word`", "word"
    };
    assert(bar.buttons.size == results.length);
    for (int i = 0; i < results.length; i++) {
        f.set_text_and_select("word", 0, 4);
        bar.buttons[i].clicked();
        Test.message("%s: %s", (!) bar.buttons[i].tooltip_text, f.editor_text());
        assert(f.editor_text() == results[i]);
        assert(!bar.buttons[i].focus_on_click);
        if (i == 5) ws_web_link_dialog(f).force_close();
    }
    foreach (var text in new string[] { "    word", "**word**" }) {
        f.set_text_and_select(text, 0, text.length);
        bar.buttons[text.has_prefix(" ") ? 9 : 13].clicked();
        assert(f.editor_text() == "word");
    }
    // Holder's own icons come with the app.
    foreach (var button in bar.buttons) {
        var name = (button.child as Gtk.Image)?.icon_name;
        if (name == null || !((!) name).has_prefix("holder-")) continue;
        try {
            resources_lookup_data("/team/holder/Holder/icons/16x16/apps/%s.svg".printf((!) name), ResourceLookupFlags.NONE);
        } catch (Error e) {
            error("%s", e.message);
        }
    }
    // Twice takes it off again, so the word stayed selected.
    f.set_text_and_select("word", 0, 4);
    bar.buttons[0].clicked();
    bar.buttons[0].clicked();
    assert(f.editor_text() == "word");

    // Under the card's title a heading starts one lower.
    f.set_text_and_select("# Title\n\nword", 9, 9);
    bar.buttons[3].clicked();
    assert(f.editor_text() == "# Title\n\n## word");
    bar.buttons[3].clicked();
    assert(f.editor_text() == "# Title\n\n### word");
    // Under a third-level heading, the next second-level one is two presses away.
    f.set_text_and_select("# Title\n### Detail\nword", 20, 20);
    foreach (var expected in new string[] { "### word", "## word", "word", "### word" }) {
        bar.buttons[3].clicked();
        assert(f.editor_text() == "# Title\n### Detail\n" + expected);
    }

    // Nothing to format in text that can't be changed.
    f.workspace.set_editor_state("word", false);
    assert(!bar.can_format && bar.menu_btn.get_sensitive());
    f.workspace.set_editor_state("word", true);
    assert(bar.can_format);

    // Hiding the buttons leaves the card's menu.
    bar.formatting_hidden = true;
    assert(!bar.buttons[0].get_mapped() && bar.menu_btn.get_visible());
}

private void test_find_and_replace_shows_hides_and_asks() {
    var f = new RecordingWorkspace();
    var bar = f.find_bar();
    var replace_row = (!) f.replace_entry().get_parent();

    f.workspace.show_find_replace_bar(false);
    assert(bar.get_reveal_child());
    assert(!replace_row.get_visible());
    f.workspace.toggle_find_replace_bar(true);
    assert(!bar.get_reveal_child());
    f.workspace.toggle_find_replace_bar(true);
    assert(bar.get_reveal_child());
    assert(replace_row.get_visible());

    f.find_entry().set_text("boiler");
    f.replace_entry().set_text("heater");
    assert(f.workspace.get_find_text() == "boiler");
    assert(f.workspace.get_replace_text() == "heater");

    f.find_entry().activate();
    av_button_with_label(f.workspace.widget, "Find Next").clicked();
    f.replace_entry().activate();
    av_button_with_label(f.workspace.widget, "Replace").clicked();
    av_button_with_label(f.workspace.widget, "Replace All").clicked();
    assert(f.events.size == 5);
    assert(f.events[0] == "find_next" && f.events[1] == "find_next");
    assert(f.events[2] == "replace" && f.events[3] == "replace" && f.events[4] == "replace_all");

    // Escape in either entry closes the bar; other keys are the entry's.
    assert(!av_press(f.find_entry(), Gdk.Key.a));
    assert(av_press(f.find_entry(), Gdk.Key.Escape));
    assert(!bar.get_reveal_child());
    f.workspace.show_find_replace_bar(true);
    assert(!av_press(f.replace_entry(), Gdk.Key.a));
    assert(av_press(f.replace_entry(), Gdk.Key.Escape));
    assert(!bar.get_reveal_child());
    f.workspace.show_find_replace_bar(true);
    f.tooltip("Close find and replace").clicked();
    assert(!bar.get_reveal_child());
    f.destroy();
}

private void test_dropped_images_are_inserted_at_their_mark() {
    var f = new RecordingWorkspace();
    var buffer = f.workspace.editor_buffer;
    buffer.set_text("Before after", -1);
    Gtk.TextIter at;
    buffer.get_iter_at_offset(out at, 7);
    var mark = buffer.create_mark(null, at, false);

    f.workspace.insert_resource_image_markdown(mark, "boiler_room.png", "r-boiler");

    assert(f.editor_text() == "Before \n![boiler room](holder://resource/r-boiler)\nafter");
    assert(mark.get_deleted());
    // A mark already gone, because its text was deleted, inserts nothing.
    f.workspace.insert_resource_image_markdown(mark, "other.png", "r-other");
    assert(!f.editor_text().contains("r-other"));

    buffer.get_iter_at_offset(out at, 0);
    var unused = buffer.create_mark(null, at, false);
    f.workspace.discard_file_drop_mark(unused);
    assert(unused.get_deleted());
    f.workspace.discard_file_drop_mark(unused);
    f.destroy();
}

private void test_saved_tags_are_highlighted_until_cleared() {
    var f = new RecordingWorkspace();
    var buffer = f.workspace.editor_buffer;
    buffer.set_text("Fix the #boiler soon", -1);
    var tag = (!) buffer.get_tag_table().lookup("holder-validated-tag");

    f.workspace.set_validated_tag_occurrences({ new HolderLinux.CardTagOccurrence("boiler", 8, 15) });
    Gtk.TextIter inside;
    buffer.get_iter_at_offset(out inside, 10);
    Gtk.TextIter outside;
    buffer.get_iter_at_offset(out outside, 2);
    assert(inside.has_tag(tag));
    assert(!outside.has_tag(tag));

    f.workspace.clear_validated_tag_highlights();
    buffer.get_iter_at_offset(out inside, 10);
    assert(!inside.has_tag(tag));
    f.destroy();
}

private void test_the_tag_style_follows_the_colour_scheme() {
    var f = new RecordingWorkspace();
    var buffer = f.workspace.editor_buffer;
    var tag = (!) buffer.get_tag_table().lookup("holder-validated-tag");
    var dir = av_temp_dir();
    av_write_scheme(dir, "holder-test-plain", "");
    av_write_scheme(dir, "holder-test-links", "<style name=\"def:link-text\" foreground=\"#123456\"/>");
    var manager = GtkSource.StyleSchemeManager.get_default();
    manager.prepend_search_path(dir);
    manager.force_rescan();

    // Without a scheme, or with one that colours neither preprocessor nor link text, tags are only
    // bold.
    buffer.set_style_scheme(null);
    assert(!tag.foreground_set);
    buffer.set_style_scheme(manager.get_scheme("holder-test-plain"));
    assert(!tag.foreground_set);
    // A scheme without a preprocessor colour lends its link colour.
    buffer.set_style_scheme(manager.get_scheme("holder-test-links"));
    assert(tag.foreground_set);
    assert(tag.foreground_rgba.to_string() == "rgb(18,52,86)");
    assert(tag.weight == Pango.Weight.SEMIBOLD);
    f.destroy();
}

private void test_tidying_and_spell_checking_reach_the_editor() {
    var f = new RecordingWorkspace();
    f.workspace.editor_buffer.set_text("Line  \n", -1);

    assert(f.workspace.tidy_editor_text("Line\n"));
    assert(f.editor_text() == "Line\n");
    assert(!f.workspace.tidy_editor_text("Line\n"));

    f.workspace.set_spell_check_enabled(false);
    assert(!f.workspace.editor_spellcheck.requested_enabled);
    f.workspace.set_spell_check_enabled(true);
    assert(f.workspace.editor_spellcheck.requested_enabled);
    f.destroy();
}

// The nth divided area around a widget, counting outwards.
private Gtk.Paned av_ancestor_paned(Gtk.Widget widget, int nth) {
    for (var at = widget.get_parent(); at != null; at = ((!) at).get_parent()) {
        if (at is Gtk.Paned && --nth == 0) {
            return (Gtk.Paned) (!) at;
        }
    }
    assert_not_reached();
}

private void test_panels_open_at_their_remembered_widths() {
    var f = new RecordingWorkspace();
    // Opened before the window has a size, each panel waits for one, then gives up.
    f.workspace.set_terminal_visible(true);
    f.workspace.set_ai_panel_visible(true);
    f.workspace.set_asset_preview_visible(true);
    av_settle();
    f.workspace.set_terminal_visible(false);
    f.workspace.set_ai_panel_visible(false);
    f.workspace.set_asset_preview_visible(false);
    f.present();

    f.workspace.set_ai_panel_width(400);
    f.workspace.set_ai_panel_visible(true);
    assert(f.workspace.is_ai_panel_visible());
    assert(f.workspace.ai_panel.widget.get_visible());
    av_settle();
    var ai_split = f.workspace.ai_split;
    assert(wait_for_condition(() => ai_split.get_width() - ai_split.get_position() == 400));
    assert(f.workspace.get_ai_panel_width_for_persist() == 400);
    // Dragging the divider afterwards is remembered.
    ai_split.set_position(ai_split.get_width() - 450);
    assert(f.workspace.get_ai_panel_width_for_persist() == 450);
    f.workspace.set_ai_panel_visible(false);
    var asset_split = av_ancestor_paned(f.workspace.asset_preview.widget, 2);
    // With the Intelligence panel closed, the asset split takes the whole width on the next layout.
    assert(wait_for_condition(() => asset_split.get_width() == ai_split.get_width()));

    f.workspace.set_asset_preview_width(400);
    f.workspace.set_asset_preview_visible(true);
    assert(f.workspace.is_asset_preview_visible());
    assert(f.toggle("Toggle Asset Preview").get_active());
    av_settle();
    assert(wait_for_condition(() => asset_split.get_width() - asset_split.get_position() == 400));
    assert(f.workspace.get_asset_preview_width_for_persist() == 400);
    asset_split.set_position(asset_split.get_width() - 420);
    assert(f.workspace.get_asset_preview_width_for_persist() == 420);
    // Closing the preview from inside it turns its header toggle off.
    f.workspace.asset_preview.close_requested();
    assert(!f.toggle("Toggle Asset Preview").get_active());

    f.workspace.set_terminal_visible(true);
    assert(f.workspace.toolbox.terminal_panel.widget.get_visible());
    var content_paned = (Gtk.Paned) (!) f.workspace.toolbox.terminal_panel.widget.get_parent();
    assert(wait_for_condition(() => content_paned.get_position() > 0));
    f.workspace.set_terminal_visible(true);
    f.workspace.set_terminal_visible(false);
    assert(!f.workspace.toolbox.terminal_panel.widget.get_visible());

    f.workspace.show_tag("boiler");
    assert(f.workspace.is_card_details_visible());
    assert(f.workspace.toolbox.card_details.page_name() == "tags");
    f.destroy();
}

private void test_card_details_open_beside_the_card() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    var details = w.toolbox.card_details;
    f.present();
    assert(!details.widget.get_visible() && details.page_name() == "links");

    w.set_card_details_width(400);
    f.toggle("Card Details: links, tags and history").set_active(true);
    assert(w.is_card_details_visible() && details.widget.get_visible());
    av_settle();
    var split = av_ancestor_paned(details.widget, 2);
    assert(wait_for_condition(() => split.get_width() - split.get_position() == 400));
    split.set_position(split.get_width() - 420);
    assert(w.get_card_details_width_for_persist() == 420);

    // The graph takes the card's place, and Card Details waits for the card to come back.
    w.toolbox.connections_tool.graph_requested();
    assert(w.open_place == "connections");
    assert(!details.widget.get_visible() && w.is_card_details_visible());
    w.show_editor_mode();
    assert(w.open_place == null && details.widget.get_visible());

    // A picked version takes the card's place, even with the editor turned off.
    f.toggle("Toggle card editor").set_active(false);
    w.toolbox.history_tool.version_opened();
    assert(w.is_showing_version() && w.content_stack.get_visible());
    foreach (var widget in av_descendants(w.content_stack)) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).get_label() == "Back to the Card") ((!) button).clicked();
    }
    assert(!w.is_showing_version());

    // Restoring it, or closing Card Details, goes back to the card too.
    w.toolbox.history_tool.version_opened();
    w.toolbox.history_tool.restore_succeeded("p1", "c1");
    assert(!w.is_showing_version());
    w.toolbox.history_tool.version_opened();
    w.set_card_details_visible(false);
    assert(!w.is_showing_version() && !details.widget.get_visible());
    f.destroy();
}

// Opening Intelligence used to push the other two out of sight.
private void test_card_details_preview_and_intelligence_fit_together() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    // Any width will do inside a scroller, however small the test's screen is.
    var scroller = new Gtk.ScrolledWindow();
    f.window.set_content(null);
    scroller.set_child(f.toast_overlay);
    f.window.set_content(scroller);
    f.present();
    var panels = av_ancestor_paned(w.asset_preview.widget, 1);
    var card_split = (Gtk.Paned) (!) panels.get_parent();
    w.set_card_details_visible(true);
    w.set_asset_preview_visible(true);
    w.set_ai_panel_visible(true);

    // Not enough room for four side by side: the preview goes above Card Details.
    w.widget.set_size_request(1100, 700);
    assert(wait_for_condition(() => w.ai_split.get_width() == 1100));
    av_settle();
    assert(panels.get_orientation() == Gtk.Orientation.VERTICAL);
    assert(w.ai_split.get_width() - w.ai_split.get_position() == 380);
    assert(card_split.get_width() - card_split.get_position() == 320);
    assert(w.asset_preview.widget.get_height() > 0 && w.toolbox.card_details.widget.get_height() > 0);
    // None of that was dragged, so nothing is remembered.
    assert(w.get_ai_panel_width_for_persist() == 0);
    assert(w.get_card_details_width_for_persist() == 0);
    assert(w.get_asset_preview_width_for_persist() == 0);

    // How the column is divided lasts while the window changes.
    panels.set_position(panels.get_height() / 4);
    w.widget.set_size_request(1120, 700);
    assert(wait_for_condition(() => w.ai_split.get_width() == 1120));
    av_settle();
    assert((panels.get_position() - panels.get_height() / 4).abs() <= 2);

    w.widget.set_size_request(1500, 700);
    assert(wait_for_condition(() => w.ai_split.get_width() == 1500));
    assert(wait_for_condition(() => panels.get_orientation() == Gtk.Orientation.HORIZONTAL));
    av_settle();
    assert(w.get_card_details_width_for_persist() == 0);
    assert(card_split.get_position() >= 400);

    // A wider Intelligence panel takes from the card, not from the panels in between.
    assert(wait_for_condition(() => card_split.get_width() == w.ai_split.get_position()));
    var beside = card_split.get_width() - card_split.get_position();
    w.ai_split.set_position(w.ai_split.get_position() - 40);
    assert(wait_for_condition(() => card_split.get_width() == w.ai_split.get_position()));
    assert(card_split.get_width() - card_split.get_position() == beside);
    assert(w.get_card_details_width_for_persist() == 0);

    // The preview is next to the card and takes that divider's change; the one between moves both.
    var details_width = w.toolbox.card_details.widget.get_width();
    var panels_width = panels.get_width();
    card_split.set_position(card_split.get_position() - 30);
    assert(wait_for_condition(() => panels.get_width() == panels_width + 30));
    assert(w.toolbox.card_details.widget.get_width() == details_width);
    assert(w.get_asset_preview_width_for_persist() > 300);
    panels.set_position(panels.get_position() - 10);
    assert(w.get_card_details_width_for_persist() > details_width);
    f.destroy();
}

private void test_a_context_click_moves_the_cursor_unless_text_is_selected() {
    var f = new RecordingWorkspace();
    f.present();
    f.set_text_with_cursor("First line\nSecond line", 0);
    av_settle();
    double x;
    double y;
    f.point_at(14, out x, out y);

    // Only a single press that opens the menu counts.
    f.workspace.move_cursor_for_context_click(2, true, x, y);
    f.workspace.move_cursor_for_context_click(1, false, x, y);
    assert(f.cursor_offset() == 0);
    // Below the text there is nowhere to go.
    f.workspace.move_cursor_for_context_click(1, true, x, f.workspace.editor_view.get_height() - 1);
    assert(f.cursor_offset() == 0);

    f.workspace.move_cursor_for_context_click(1, true, x, y);
    assert(f.cursor_offset() == 14 || f.cursor_offset() == 15);

    f.set_text_and_select("First line\nSecond line", 0, 5);
    f.workspace.move_cursor_for_context_click(1, true, x, y);
    assert(f.selection() == "First");

    // A press without an event behind it, as when the gesture is driven directly, is ignored.
    var click = (Gtk.GestureClick) av_newest_controller(f.workspace.editor_view, typeof(Gtk.GestureClick));
    click.pressed(1, x, y);
    assert(f.selection() == "First");
    f.destroy();
}

private bool ws_drop(RecordingWorkspace f, Gdk.FileList? files, double x, double y) {
    var target = (Gtk.DropTarget) av_newest_controller(f.workspace.editor_view, typeof(Gtk.DropTarget));
    var value = Value(typeof(Gdk.FileList));
    value.set_boxed(files);
    bool accepted = false;
    Signal.emit_by_name(target, "drop", value, x, y, out accepted);
    return accepted;
}

private void test_dropped_files_are_handed_on_with_a_mark_where_they_landed() {
    var f = new RecordingWorkspace();
    f.present();
    f.set_text_with_cursor("First line\nSecond line", 3);
    av_settle();
    double x;
    double y;
    f.point_at(14, out x, out y);
    File[] files = { File.new_for_path("/tmp/one.png"), File.new_for_path("/tmp/two.png") };

    assert(ws_drop(f, new Gdk.FileList.from_array(files), x, y));
    assert(f.events.size == 2);
    assert(f.events[0] == "file_dropped|one.png" && f.events[1] == "file_dropped|two.png");
    Gtk.TextIter at;
    f.workspace.editor_buffer.get_iter_at_mark(out at, f.dropped_marks[0]);
    assert(at.get_line() == 1);

    // Dropped below the text, the files go where the cursor is.
    assert(ws_drop(f, new Gdk.FileList.from_array({ File.new_for_path("/tmp/three.png") }),
                   x, f.workspace.editor_view.get_height() - 1));
    f.workspace.editor_buffer.get_iter_at_mark(out at, f.dropped_marks[2]);
    assert(at.get_offset() == 3);

    assert(!ws_drop(f, null, x, y));
    assert(!ws_drop(f, new Gdk.FileList.from_array({}), x, y));
    f.destroy();
}

private void test_enter_continues_and_ends_lists() {
    var f = new RecordingWorkspace();
    f.workspace.editor_view.set_editable(true);

    f.set_text_with_cursor("- milk", 6);
    assert(f.key(Gdk.Key.Return));
    assert(f.editor_text() == "- milk\n- ");

    // Enter on an empty item ends the list.
    assert(f.key(Gdk.Key.Return));
    assert(f.editor_text() == "- milk\n\n");

    // Plain text, a selection or a modifier leaves Enter to the editor.
    f.set_text_with_cursor("plain", 5);
    assert(!f.key(Gdk.Key.Return));
    f.set_text_and_select("- milk", 2, 6);
    assert(!f.key(Gdk.Key.Return));
    f.set_text_with_cursor("- milk", 6);
    assert(!f.key(Gdk.Key.Return, Gdk.ModifierType.SHIFT_MASK));

    // A read-only editor leaves every key alone.
    f.workspace.editor_view.set_editable(false);
    assert(!f.key(Gdk.Key.Return));
    assert(!f.key(Gdk.Key.b, HolderLinux.MainKey.mask()));
    f.destroy();
}

private void test_formatting_shortcuts_wrap_and_unwrap_text() {
    var f = new RecordingWorkspace();
    f.workspace.editor_view.set_editable(true);

    f.set_text_and_select("make word bold", 5, 9);
    assert(f.key(Gdk.Key.b, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "make **word** bold");
    assert(f.selection() == "word");

    // The same shortcut on the marked word takes the markers away again.
    assert(f.key(Gdk.Key.b, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "make word bold");

    // With no selection the markers go around the cursor.
    f.set_text_with_cursor("ab", 1);
    assert(f.key(Gdk.Key.i, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "a**b");
    assert(f.cursor_offset() == 2);

    // A selection across lines is wrapped as it is.
    f.set_text_and_select("**one\ntwo**", 2, 9);
    assert(f.key(Gdk.Key.b, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "****one\ntwo****");

    // A selection that is already a link is left as it is.
    f.set_text_and_select("see [[Card 1]] here", 4, 14);
    assert(f.key(Gdk.Key.l, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "see [[Card 1]] here");

    // Keys that are not shortcuts are the editor's.
    f.set_text_with_cursor("ab", 1);
    assert(!f.key(Gdk.Key.q, HolderLinux.MainKey.mask()));
    assert(!f.key(Gdk.Key.b, HolderLinux.MainKey.mask() | Gdk.ModifierType.ALT_MASK));
    // Ctrl is not the main key on a Mac, nor ⌘ elsewhere.
    assert(!f.key(Gdk.Key.b, HolderLinux.MainKey.mask(HolderLinux.PLATFORM != "darwin")));
    f.destroy();
}

private void test_line_shortcuts_change_whole_lines() {
    var f = new RecordingWorkspace();
    f.workspace.editor_view.set_editable(true);

    f.set_text_with_cursor("Title", 2);
    assert(f.key(Gdk.Key.slash, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "# Title");

    f.set_text_and_select("- one\n- two", 0, 11);
    assert(f.key(Gdk.Key.bracketright, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "    - one\n    - two");
    // The selection still covers both lines.
    assert(f.selection() == "    - one\n    - two");

    // Outdenting leaves a line that has nothing to take away as it is.
    f.set_text_and_select("    - one\n- two", 0, 15);
    assert(f.key(Gdk.Key.bracketleft, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "- one\n- two");
    f.destroy();
}

private void test_clearing_formatting_handles_selections_and_lines() {
    var f = new RecordingWorkspace();
    f.workspace.editor_view.set_editable(true);

    f.set_text_and_select("a **b** c", 2, 7);
    assert(f.key(Gdk.Key.backslash, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "a b c");

    // Plain selected text has nothing to clear.
    f.set_text_and_select("plain", 0, 5);
    assert(f.key(Gdk.Key.backslash, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "plain");

    // Without a selection, the line's structure goes.
    f.set_text_with_cursor("# Title", 3);
    assert(f.key(Gdk.Key.backslash, HolderLinux.MainKey.mask()));
    assert(f.editor_text() == "Title");
    f.destroy();
}

private void test_search_results_list_their_titles_and_snippets() {
    var f = new RecordingWorkspace();
    f.search_store.append(new HolderLinux.SearchCardResult("c1", "Boiler service", 2, 1, "booked for Tuesday", 1.0));
    f.workspace.show_search_mode();
    f.present();

    assert(wait_for_condition(() => av_find_label(f.workspace.widget, "Boiler service") != null));
    assert(av_find_label(f.workspace.widget, "booked for Tuesday") != null);
    f.workspace.search_list.activate(0);
    assert(f.events.contains("search_result|0"));
    f.destroy();
}

internal void register_workspace_pane_tests() {
    av_add_test("/app_views/workspace/header_buttons", test_the_header_buttons_raise_their_requests);
    av_add_test("/app_views/workspace/long_title", test_a_long_title_does_not_widen_the_window);
    av_add_test("/app_views/workspace/search_and_editor_toggles", test_the_search_and_editor_toggles_hide_their_parts);
    av_add_test("/app_views/workspace/app_message", test_an_app_message_offers_troubleshooting);
    av_add_test("/app_views/workspace/search_entry", test_the_search_entry_raises_its_requests);
    av_add_test("/app_views/workspace/find_replace", test_find_and_replace_shows_hides_and_asks);
    av_add_test("/app_views/workspace/code_blocks", test_code_blocks_are_coloured_by_their_language);
    av_add_test("/app_views/workspace/code_blocks_examples", test_the_example_card_is_coloured);
    av_add_test("/app_views/workspace/code_blocks_quick", test_typing_and_long_code_stay_quick);
    av_add_test("/app_views/workspace/code_blocks_closed", test_a_closed_card_is_not_coloured);
    av_add_test("/app_views/workspace/code_blocks_finding", test_finding_code_blocks_and_their_language);
    av_add_test("/app_views/workspace/web_link", test_a_web_link_is_asked_for);
    av_add_test("/app_views/workspace/card_bar", test_the_cards_bar_formats_the_text);
    av_add_test("/app_views/workspace/dropped_images", test_dropped_images_are_inserted_at_their_mark);
    av_add_test("/app_views/workspace/card_details", test_card_details_open_beside_the_card);
    av_add_test("/app_views/workspace/three_panels", test_card_details_preview_and_intelligence_fit_together);
    av_add_test("/app_views/workspace/tag_highlights", test_saved_tags_are_highlighted_until_cleared);
    av_add_test("/app_views/workspace/tag_style", test_the_tag_style_follows_the_colour_scheme);
    av_add_test("/app_views/workspace/tidy_and_spelling", test_tidying_and_spell_checking_reach_the_editor);
    av_add_test("/app_views/workspace/panels", test_panels_open_at_their_remembered_widths);
    av_add_test("/app_views/workspace/context_click", test_a_context_click_moves_the_cursor_unless_text_is_selected);
    av_add_test("/app_views/workspace/file_drop", test_dropped_files_are_handed_on_with_a_mark_where_they_landed);
    av_add_test("/app_views/workspace/list_enter", test_enter_continues_and_ends_lists);
    av_add_test("/app_views/workspace/inline_shortcuts", test_formatting_shortcuts_wrap_and_unwrap_text);
    av_add_test("/app_views/workspace/line_shortcuts", test_line_shortcuts_change_whole_lines);
    av_add_test("/app_views/workspace/clear_formatting", test_clearing_formatting_handles_selections_and_lines);
    av_add_test("/app_views/workspace/search_results", test_search_results_list_their_titles_and_snippets);
}

}
