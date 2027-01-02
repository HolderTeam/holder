using GLib;

namespace HolderLinuxTests {

private Gtk.Button? find_button_with_label(Gtk.Widget root, string label) {
    if (root is Gtk.Button) {
        var button = (Gtk.Button) root;
        if (button.get_label() == label) {
            return button;
        }
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        var match = find_button_with_label(child, label);
        if (match != null) {
            return match;
        }
        child = child.get_next_sibling();
    }
    return null;
}

private Gtk.Button? find_button_with_tooltip(Gtk.Widget root, string tooltip) {
    if (root is Gtk.Button && root.get_tooltip_text() == tooltip) {
        return (Gtk.Button) root;
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        var match = find_button_with_tooltip(child, tooltip);
        if (match != null) {
            return match;
        }
        child = child.get_next_sibling();
    }
    return null;
}

private string collect_widget_text(Gtk.Widget widget) {
    if (widget is Gtk.Label) {
        return ((Gtk.Label) widget).get_text();
    }

    var builder = new StringBuilder();
    Gtk.Widget? child = widget.get_first_child();
    while (child != null) {
        builder.append(collect_widget_text(child));
        builder.append("\n");
        child = child.get_next_sibling();
    }
    return builder.str;
}

private void collect_text_views(Gtk.Widget root, Gee.ArrayList<Gtk.TextView> views) {
    if (root is Gtk.TextView) {
        views.add((Gtk.TextView) root);
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        collect_text_views(child, views);
        child = child.get_next_sibling();
    }
}

private Gtk.TextView panel_prompt_view(HolderLinux.AiPanel panel) {
    var views = new Gee.ArrayList<Gtk.TextView>();
    collect_text_views(panel.widget, views);
    foreach (var view in views) {
        if (view.get_editable()) {
            return view;
        }
    }
    assert_not_reached();
}

private Gtk.TextView panel_output_view(HolderLinux.AiPanel panel) {
    var views = new Gee.ArrayList<Gtk.TextView>();
    collect_text_views(panel.widget, views);
    foreach (var view in views) {
        if (!view.get_editable()) {
            return view;
        }
    }
    assert_not_reached();
}

private string text_buffer_contents(Gtk.TextBuffer buffer) {
    Gtk.TextIter start;
    Gtk.TextIter end;
    buffer.get_bounds(out start, out end);
    return buffer.get_text(start, end, false);
}

private string output_text(HolderLinux.AiPanel panel) {
    return text_buffer_contents(panel_output_view(panel).get_buffer());
}

private Gtk.Label? find_label_with_prefix(Gtk.Widget root, string prefix) {
    if (root is Gtk.Label) {
        var label = (Gtk.Label) root;
        if (label.get_text().has_prefix(prefix)) {
            return label;
        }
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        var match = find_label_with_prefix(child, prefix);
        if (match != null) {
            return match;
        }
        child = child.get_next_sibling();
    }
    return null;
}

private void collect_dropdowns(Gtk.Widget root, Gee.ArrayList<Gtk.DropDown> dropdowns) {
    if (root is Gtk.DropDown) {
        dropdowns.add((Gtk.DropDown) root);
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        collect_dropdowns(child, dropdowns);
        child = child.get_next_sibling();
    }
}

private Gtk.DropDown panel_dropdown(HolderLinux.AiPanel panel, int index) {
    var dropdowns = new Gee.ArrayList<Gtk.DropDown>();
    collect_dropdowns(panel.widget, dropdowns);
    assert(dropdowns.size > index);
    return dropdowns[index];
}

private uint dropdown_item_count(Gtk.DropDown dropdown) {
    var model = dropdown.get_model();
    assert(model != null);
    return ((!) model).get_n_items();
}

private HolderLinux.AiRunnerInfo runner(string id,
                                        string name,
                                        bool available,
                                        string[] model_names) {
    var models = new Gee.ArrayList<string>();
    foreach (var model in model_names) {
        models.add(model);
    }
    return new HolderLinux.AiRunnerInfo(
        id,
        name,
        "ollama",
        "http://localhost:11434",
        "manual",
        true,
        1,
        1,
        new HolderLinux.AiRunnerRuntimeInfo(
            true,
            available,
            false,
            1,
            "1.0",
            "",
            models,
            new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
        )
    );
}

private HolderLinux.AiCapabilitiesInfo capabilities() {
    return new HolderLinux.AiCapabilitiesInfo(
        true,
        "",
        1,
        "1.0",
        "user",
        new Gee.ArrayList<string>(),
        new Gee.ArrayList<string>()
    );
}

private HolderLinux.AiStatusInfo status() {
    return new HolderLinux.AiStatusInfo(
        1,
        true,
        "",
        0,
        0,
        0,
        new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
    );
}

private HolderLinux.AiNudge title_nudge() {
    var suggestions = new Gee.ArrayList<string>();
    suggestions.add("Thread Roles in Holder");
    suggestions.add("Socket Mechanics vs App Work");
    return new HolderLinux.AiNudge(
        "n1",
        "card.title_suggestion",
        "p1",
        "c1",
        "Suggest a title",
        "",
        "fp",
        "commit",
        1,
        suggestions
    );
}

private void test_prompt_output_thread_state_and_buttons() {
    var panel = new HolderLinux.AiPanel();
    int send_calls = 0;
    int new_thread_calls = 0;
    int refresh_calls = 0;
    panel.send_requested.connect(() => {
        send_calls++;
    });
    panel.new_thread_requested.connect(() => {
        new_thread_calls++;
    });
    panel.status_refresh_requested.connect(() => {
        refresh_calls++;
    });

    panel_prompt_view(panel).get_buffer().set_text("hello", -1);
    assert(panel.get_prompt_text() == "hello");
    panel.clear_prompt();
    assert(panel.get_prompt_text() == "");

    panel.set_thread_title(null);
    assert(((!) find_label_with_prefix(panel.widget, "Thread:")).get_text() == "Thread: none selected");
    panel.set_thread_title("  ");
    assert(((!) find_label_with_prefix(panel.widget, "Thread:")).get_text() == "Thread: none selected");
    panel.set_thread_title("Planning");
    assert(((!) find_label_with_prefix(panel.widget, "Thread:")).get_text() == "Thread: Planning");

    panel.append_output(HolderLinux.AiMessageKind.PROMPT, "", "First");
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "gpt", "Second");
    assert(output_text(panel).has_prefix("First"));
    assert(output_text(panel).has_suffix("\n\ngpt\nSecond"));
    panel.append_output_chunk(" chunk");
    assert(output_text(panel).has_suffix(" chunk"));
    var transcript = new HolderLinux.AiTranscript();
    transcript.add(HolderLinux.AiMessageKind.PROMPT, "", "Question");
    transcript.add(HolderLinux.AiMessageKind.REPLY, "Assistant", "Answer");
    panel.show_transcript(transcript);
    assert(output_text(panel) == "Question\n\nAssistant\nAnswer");
    // Only a stored reply can become a card.
    assert(find_button_with_label(panel.widget, "Copy to card") == null);
    transcript.add(HolderLinux.AiMessageKind.REPLY, "Assistant", "Stored", "m1", "Question");
    panel.show_transcript(transcript);
    var copied = "";
    panel.copy_to_card_requested.connect((reply) => { copied = reply.message_id; });
    ((!) find_button_with_label(panel.widget, "Copy to card")).clicked();
    assert(copied == "m1");
    panel.show_transcript(new HolderLinux.AiTranscript());
    assert(find_button_with_label(panel.widget, "Copy to card") == null);

    panel.set_send_enabled(false);
    assert(!((!) find_button_with_label(panel.widget, "Send")).get_sensitive());
    panel.set_send_enabled(true);
    assert(((!) find_button_with_label(panel.widget, "Send")).get_sensitive());

    var send_btn = find_button_with_label(panel.widget, "Send");
    var new_thread_btn = find_button_with_label(panel.widget, "New Thread");
    var refresh_btn = find_button_with_tooltip(panel.widget, "Refresh Intelligence status");
    assert(send_btn != null);
    assert(new_thread_btn != null);
    assert(refresh_btn != null);

    ((!) send_btn).clicked();
    ((!) new_thread_btn).clicked();
    ((!) refresh_btn).clicked();
    assert(send_calls == 1);
    assert(new_thread_calls == 1);
    assert(refresh_calls == 1);
}

private bool shows_markdown(HolderLinux.AiPanel panel, string needle) {
    Gtk.TextIter start;
    Gtk.TextIter found;
    panel_output_view(panel).get_buffer().get_start_iter(out start);
    assert(start.forward_search(needle, Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    foreach (var tag in found.get_tags()) {
        if (tag.name == null || !tag.name.has_prefix("holder-")) return true;
    }
    return false;
}

private void test_replies_are_highlighted_like_cards() {
    var panel = new HolderLinux.AiPanel();
    var cards = new GtkSource.Buffer(null);
    panel.follow_scheme_of(cards);
    var schemes = GtkSource.StyleSchemeManager.get_default();
    var replies = (GtkSource.Buffer) panel_output_view(panel).get_buffer();
    var theme = Adw.StyleManager.get_default();
    theme.color_scheme = Adw.ColorScheme.FORCE_LIGHT;
    cards.set_style_scheme(schemes.get_scheme("classic"));
    assert(replies.get_style_scheme().get_id() == "classic");
    // The variant follows the app, even where the cards' own scheme does not.
    cards.set_style_scheme(schemes.get_scheme("Adwaita-dark"));
    assert(replies.get_style_scheme().get_id() == "Adwaita");
    theme.color_scheme = Adw.ColorScheme.FORCE_DARK;
    assert(replies.get_style_scheme().get_id() == "Adwaita-dark");
    theme.color_scheme = Adw.ColorScheme.FORCE_LIGHT;

    var transcript = new HolderLinux.AiTranscript();
    transcript.add(HolderLinux.AiMessageKind.PROMPT, "", "# asked **this**");
    transcript.add(HolderLinux.AiMessageKind.REPLY, "Assistant (gpt)", "# Heading\n\nSome **strong** and plain words");
    panel.show_transcript(transcript);
    assert(!shows_markdown(panel, "# asked"));
    assert(!shows_markdown(panel, "**this"));
    assert(!shows_markdown(panel, "Assistant"));
    assert(shows_markdown(panel, "# Heading"));
    assert(shows_markdown(panel, "**strong"));
    assert(!shows_markdown(panel, "plain words"));

    // Markdown is recognised when it arrives in pieces, and the text stays as it was written.
    panel.append_output(HolderLinux.AiMessageKind.NOTE, "", "# note");
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "Assistant", "Now *");
    panel.append_output_chunk("*bold");
    panel.append_output_chunk("** text");
    assert(!shows_markdown(panel, "# note"));
    assert(shows_markdown(panel, "**bold"));
    assert(output_text(panel).has_suffix("# note\n\nAssistant\nNow **bold** text"));

    // Code left open in one message must not turn the next one into code.
    panel.append_output(HolderLinux.AiMessageKind.PROMPT, "", "```\nleft open");
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "Assistant", "ordinary answer\n\n```\ncode");
    assert(!shows_markdown(panel, "ordinary answer"));
    panel.append_output_chunk(" stays open");
    assert(shows_markdown(panel, "stays open"));
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "Assistant", "another answer");
    assert(!shows_markdown(panel, "another answer"));

    // A new colour scheme reaches the styles already on screen.
    Gtk.TextIter start;
    Gtk.TextIter found;
    panel_output_view(panel).get_buffer().get_start_iter(out start);
    assert(start.forward_search("# Heading", Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    var style = found.get_tags().nth_data(0);
    var before = style.foreground_rgba;
    cards.set_style_scheme(schemes.get_scheme("classic"));
    assert(!style.foreground_rgba.equal(before));
}

private Gdk.RGBA pixel_at(Gdk.Texture texture, int x, int y) {
    var pixels = new uint8[texture.width * texture.height * 4];
    texture.download(pixels, texture.width * 4);
    var i = (y * texture.width + x) * 4;
    return { pixels[i] / 255f, pixels[i + 1] / 255f, pixels[i + 2] / 255f, 1 };
}

private void test_only_complete_reply_links_request_cards() {
    var panel = new HolderLinux.AiPanel();
    var window = new Gtk.Window() { default_width = 520, default_height = 680, child = panel.widget };
    window.present();
    var view = (HolderLinux.AiConversationTextView) panel_output_view(panel);
    var buffer = view.get_buffer();
    var requests = new Gee.ArrayList<string>();
    panel.card_requested.connect((target) => requests.add(target));
    var ctrl = HolderLinux.MainKey.mask();
    var transcript = new HolderLinux.AiTranscript();
    transcript.add(HolderLinux.AiMessageKind.PROMPT, "", "See [[Prompt]]");
    transcript.add(HolderLinux.AiMessageKind.NOTE, "", "Read [[Note]]");
    transcript.add(HolderLinux.AiMessageKind.REPLY, "Assistant", "# Café **[[Phare à marée]]** then\n- [[Next]]");
    panel.show_transcript(transcript);
    assert(wait_for_condition(() => view.get_width() > 0 && view.get_mapped()));
    settle();
    Gtk.TextIter start, found;
    buffer.get_start_iter(out start);
    foreach (var text in new string[] { "Prompt", "Note", "Assistant", "then" }) {
        assert(start.forward_search(text, Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
        buffer.place_cursor(found);
        assert(!view.open_with_key(Gdk.Key.Return, ctrl));
    }
    assert(start.forward_search("marée", Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    buffer.place_cursor(found);
    assert(!view.open_with_key(Gdk.Key.Return, 0));
    assert(view.open_with_key(Gdk.Key.Return, ctrl));
    assert(requests.size == 1 && requests[0] == "Phare à marée");

    assert(start.forward_search("[[Next", Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    Gdk.Rectangle rect;
    view.get_iter_location(found, out rect);
    int x, y;
    view.buffer_to_window_coords(Gtk.TextWindowType.WIDGET, rect.x + 1, rect.y + rect.height / 2, out x, out y);
    assert(view.open_at_point(x, y));
    assert(requests.size == 2 && requests[1] == "Next");

    panel.append_output(HolderLinux.AiMessageKind.REPLY, "", "https://example.org [[Part");
    buffer.get_start_iter(out start);
    assert(start.forward_search("https", Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    buffer.place_cursor(found);
    assert(!view.open_with_key(Gdk.Key.Return, ctrl));
    assert(start.forward_search("Part", Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
    buffer.place_cursor(found);
    assert(!view.open_with_key(Gdk.Key.Return, ctrl));
    panel.append_output_chunk(" two]]");
    assert(view.open_with_key(Gdk.Key.KP_Enter, ctrl));
    assert(requests.size == 3 && requests[2] == "Part two");
    Gtk.TextIter last;
    buffer.get_end_iter(out last);
    buffer.place_cursor(last);
    assert(view.open_with_key(Gdk.Key.Return, ctrl));
    buffer.get_start_iter(out start);
    buffer.select_range(start, last);
    assert(!view.open_with_key(Gdk.Key.Return, ctrl));
    window.destroy();
}

private void test_shell_examples_are_not_card_links() {
    var conversation = new HolderLinux.AiConversationView();
    var view = conversation.widget;
    var buffer = view.buffer;
    string? request = null;
    view.card_requested.connect((target) => request = target);
    conversation.append(HolderLinux.AiMessageKind.REPLY, "", "Café\n```bash\n");
    conversation.append_to_reply("if [[ -f notes.txt ]]; then\n  echo ok\nfi\n```\n");
    conversation.append_to_reply("Use `[[ $a == b ]]`[[Result]]\n    [[Indented]]\n");
    conversation.append_to_reply("~~~sh\n[[Unclosed]]");
    conversation.append(HolderLinux.AiMessageKind.REPLY, "", "**[[Next]]**");
    Gtk.TextIter start, found;
    buffer.get_start_iter(out start);
    foreach (var text in new string[] { "notes.txt", "$a", "Indented", "Unclosed" }) {
        assert(start.forward_search(text, Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
        assert(!found.has_tag(view.card_link));
        buffer.place_cursor(found);
        assert(!view.open_with_key(Gdk.Key.Return, HolderLinux.MainKey.mask()));
    }
    assert(request == null);
    foreach (var text in new string[] { "Result", "Next" }) {
        assert(start.forward_search(text, Gtk.TextSearchFlags.TEXT_ONLY, out found, null, null));
        buffer.place_cursor(found);
        assert(view.open_with_key(Gdk.Key.Return, HolderLinux.MainKey.mask()));
        assert(request == text);
    }
}

private void test_copy_buttons_share_a_tab_stop() {
    var panel = new HolderLinux.AiPanel();
    var window = new Gtk.Window() { default_width = 400, default_height = 600, child = panel.widget };
    window.present();
    var transcript = new HolderLinux.AiTranscript();
    var answer = "Answer" + string.nfill(60, '\n') + "End"; // Too long for two buttons to be on screen.
    foreach (var id in new string[] { "m1", "m2", "m3" }) {
        transcript.add(HolderLinux.AiMessageKind.REPLY, "gpt", answer, id, "Question");
    }
    panel.show_transcript(transcript);
    panel.show_transcript(transcript); // The buttons of the first are gone.
    var view = (HolderLinux.AiConversationTextView) panel_output_view(panel);
    assert(wait_for_condition(() => view.get_mapped()));
    settle();
    var copied = "";
    panel.copy_to_card_requested.connect((reply) => { copied += reply.message_id + " "; });

    assert(view.grab_focus());
    assert(view.child_focus(Gtk.DirectionType.TAB_FORWARD));
    uint[] keys = { Gdk.Key.Down, Gdk.Key.Up, Gdk.Key.Up, Gdk.Key.Up, Gdk.Key.Down, 0 };
    foreach (var key in keys) {
        var button = (Gtk.Button) window.get_focus();
        button.clicked();
        assert(wait_for_condition(() => { // It has scrolled into view.
            Graphene.Rect at;
            return button.compute_bounds(view, out at) && at.origin.y >= 0 &&
                at.origin.y + at.size.height <= view.get_height();
        }));
        assert(view.move_between_actions(key) == (key != 0));
    }
    assert(copied == "m3 m3 m2 m1 m1 m2 ");
    assert(!view.child_focus(Gtk.DirectionType.TAB_FORWARD)); // On to what follows the conversation.
    assert(view.child_focus(Gtk.DirectionType.TAB_BACKWARD));
    assert(window.get_focus() == view);
    assert(!view.move_between_actions(Gdk.Key.Up)); // The text cursor's again.
    assert(!view.child_focus(Gtk.DirectionType.TAB_BACKWARD));

    // The dot before each button isn't part of the text, so it isn't copied.
    assert(output_text(panel).has_prefix("gpt\nAnswer"));
    window.destroy();
}

private void test_prompts_have_a_bubble() {
    var panel = new HolderLinux.AiPanel();
    var window = new Gtk.Window() { default_width = 400, default_height = 600, child = panel.widget };
    window.present();
    panel.append_output(HolderLinux.AiMessageKind.PROMPT, "", "Question");
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "gpt", "Answer");
    var view = panel_output_view(panel);
    assert(wait_for_condition(() => view.get_width() > 0 && view.get_mapped()));
    settle();

    var snapshot = new Gtk.Snapshot();
    new Gtk.WidgetPaintable(view).snapshot(snapshot, view.get_width(), view.get_height());
    var bounds = Graphene.Rect().init(0, 0, view.get_width(), view.get_height());
    var texture = ((!) window.get_renderer()).render_texture((!) snapshot.free_to_node(), bounds);
    Gtk.TextIter line;
    Gdk.Rectangle at;
    view.get_buffer().get_start_iter(out line);
    view.get_iter_location(line, out at);
    int right = view.get_width() - 14; // Past the text, inside the bubble.
    int x;
    int y;
    view.buffer_to_window_coords(Gtk.TextWindowType.WIDGET, 0, at.y + at.height / 2, out x, out y);
    var bubble = pixel_at(texture, right, y);
    assert(!bubble.equal(pixel_at(texture, 3, y))); // The indent beside the bubble.
    view.get_buffer().get_end_iter(out line);
    view.get_iter_location(line, out at);
    view.buffer_to_window_coords(Gtk.TextWindowType.WIDGET, 0, at.y + at.height / 2, out x, out y);
    assert(!bubble.equal(pixel_at(texture, right, y))); // The reply has none.
    window.destroy();
}

private void test_a_bubble_fits_after_switching_threads() {
    var panel = new HolderLinux.AiPanel();
    var window = new Gtk.Window() { default_width = 400, default_height = 600, child = panel.widget };
    window.present();
    var view = panel_output_view(panel);
    assert(wait_for_condition(() => view.get_width() > 0 && view.get_mapped()));
    var before = new HolderLinux.AiTranscript();
    before.add(HolderLinux.AiMessageKind.PROMPT, "", "Hello");
    before.add(HolderLinux.AiMessageKind.REPLY, "gpt", "One\n\nTwo\n\nThree");
    var after = new HolderLinux.AiTranscript();
    after.add(HolderLinux.AiMessageKind.PROMPT, "", "Question");
    after.add(HolderLinux.AiMessageKind.REPLY, "gpt", "a\nb\nc\nd\ne\nf\ng\nh");

    for (int i = 0; i < 6; i++) {
        // Change the text as a frame starts, so that GTK has no idle time to measure it before drawing.
        // Take what that same frame drew, as later ones would correct a wrong bubble.
        var changed = false;
        var drawn = false;
        var clock = (!) view.get_frame_clock();
        var starting = clock.update.connect(() => {
            if (!changed) panel.show_transcript(i % 2 == 0 ? before : after);
            changed = true;
        });
        var finished = clock.after_paint.connect(() => { drawn = changed; });
        view.queue_draw();
        clock.request_phase(Gdk.FrameClockPhase.UPDATE);
        while (!drawn) MainContext.default().iteration(true);
        clock.disconnect(starting);
        clock.disconnect(finished);

        var snapshot = new Gtk.Snapshot();
        new Gtk.WidgetPaintable(view).snapshot(snapshot, view.get_width(), view.get_height());
        var bounds = Graphene.Rect().init(0, 0, view.get_width(), view.get_height());
        var texture = ((!) window.get_renderer()).render_texture((!) snapshot.free_to_node(), bounds);
        Gtk.TextIter line;
        Gdk.Rectangle at;
        view.get_buffer().get_iter_at_line(out line, 3); // The reply's first line.
        view.get_iter_location(line, out at);
        int x;
        int y;
        view.buffer_to_window_coords(Gtk.TextWindowType.WIDGET, 0, at.y + at.height / 2, out x, out y);
        assert(pixel_at(texture, view.get_width() - 14, y).equal(pixel_at(texture, 3, y)));
    }
    window.destroy();
}

private void test_empty_boxes_say_what_they_are_for() {
    var panel = new HolderLinux.AiPanel();
    var ask = (!) find_label_with_prefix(panel.widget, "Ask something");
    var replies = (!) find_label_with_prefix(panel.widget, "Replies appear here");
    assert(ask.get_visible() && !ask.get_can_target());
    assert(replies.get_visible() && !replies.get_can_target());

    panel_prompt_view(panel).get_buffer().set_text("Hello", -1);
    assert(!ask.get_visible());
    assert(replies.get_visible());
    panel.clear_prompt();
    assert(ask.get_visible());

    panel.append_output(HolderLinux.AiMessageKind.PROMPT, "", "Hi");
    assert(!replies.get_visible());
    panel.show_transcript(new HolderLinux.AiTranscript());
    assert(replies.get_visible());
}

private void test_render_status_updates_runner_and_model_selection() {
    var panel = new HolderLinux.AiPanel();
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(runner("r1", "Local", true, {"mistral", "llama"}));
    runners.add(runner("r2", "Remote", false, {"gpt"}));

    panel.render_status(capabilities(), status(), runners);

    var runner_dropdown = panel_dropdown(panel, 0);
    var model_dropdown = panel_dropdown(panel, 1);
    assert(dropdown_item_count(runner_dropdown) == 2);
    assert(dropdown_item_count(model_dropdown) == 3);
    assert(panel.get_selected_runner_id() == "r1");
    assert(panel.get_selected_model_name() == null);

    model_dropdown.set_selected(2);
    assert(panel.get_selected_model_name() == "llama");

    runner_dropdown.set_selected(1);
    assert(panel.get_selected_runner_id() == "r2");
    assert(dropdown_item_count(model_dropdown) == 2);
    model_dropdown.set_selected(1);
    assert(panel.get_selected_model_name() == "gpt");

    panel.render_status_error("offline");
}

private void test_refresh_nudges_without_context_hides_section() {
    var panel = new HolderLinux.AiPanel();
    panel.refresh_nudges(null, null);

    assert(wait_for_condition(() => !collect_widget_text(panel.widget).contains("Suggest a title")));
}

private void test_title_suggestion_nudge_renders_and_applies() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());

    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);

    string applied_nudge_id = "";
    string applied_card_id = "";
    string applied_title = "";
    panel.title_suggestion_apply_requested.connect((nudge_id, card_id, title) => {
        applied_nudge_id = nudge_id;
        applied_card_id = card_id;
        applied_title = title;
    });

    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Thread Roles in Holder")));
    assert(api.list_ai_nudges_calls == 1);
    assert(api.last_nudge_project_id == "p1");
    assert(api.last_nudge_card_id == "c1");

    var text = collect_widget_text(panel.widget);
    assert(text.contains("Suggest a title"));
    assert(text.contains("Thread Roles in Holder"));
    assert(text.contains("Socket Mechanics vs App Work"));

    var apply_btn = find_button_with_label(panel.widget, "Apply");
    assert(apply_btn != null);
    ((!) apply_btn).clicked();

    assert(applied_nudge_id == "n1");
    assert(applied_card_id == "c1");
    assert(applied_title == "Thread Roles in Holder");
}

private void test_dismiss_nudge_calls_api_and_refreshes() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());

    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Thread Roles in Holder")));

    var dismiss_btn = find_button_with_label(panel.widget, "Dismiss");
    assert(dismiss_btn != null);
    ((!) dismiss_btn).clicked();

    assert(wait_for_condition(() => api.dismiss_ai_nudge_calls == 1));
    assert(api.last_dismissed_nudge_id == "n1");
    assert(wait_for_condition(() => api.list_ai_nudges_calls >= 2));
    assert(api.last_nudge_project_id == "p1");
    assert(api.last_nudge_card_id == "c1");
}

private void test_refresh_nudges_leaves_unchanged_ones_and_shows_better_wording() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());

    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Thread Roles in Holder")));
    var button = find_button_with_label(panel.widget, "Apply");
    assert(button != null);

    // Nothing new: the same buttons, so one being pressed isn't replaced.
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => api.list_ai_nudges_calls == 2));
    while (MainContext.default().iteration(false)) { }
    assert(find_button_with_label(panel.widget, "Apply") == button);

    var better = title_nudge();
    better.suggestions.set(0, "How Holder Shares Out Threads");
    api.ai_nudges.set(0, better);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("How Holder Shares Out Threads")));
    assert(!collect_widget_text(panel.widget).contains("Thread Roles in Holder"));
}

private void test_refresh_nudges_failure_hides_section_and_logs_debug() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());
    api.fail_list_ai_nudges = true;

    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    string debug_line = "";
    panel.debug_log_requested.connect((line) => {
        debug_line = line;
    });

    panel.refresh_nudges("p1", "c1");

    assert(wait_for_condition(() => debug_line.contains("NUDGE_LIST_ERROR")));
    assert(!collect_widget_text(panel.widget).contains("Suggest a title"));
}

private void settle() {
    while (MainContext.default().iteration(false)) {}
}

private HolderLinux.AiNudge summary_nudge() {
    return new HolderLinux.AiNudge(
        "n2", "card.summary", "p1", "c1", "Link related cards",
        "Remember to link the related cards.", "fp", "commit", 1
    );
}

private Gee.ArrayList<HolderLinux.AiRunnerInfo> two_runners() {
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(runner("r1", "Local", true, {"mistral", "llama"}));
    runners.add(runner("r2", "Remote", false, {"gpt"}));
    return runners;
}

private void test_the_settings_are_loaded_and_their_events_passed_on() {
    var api = new MainControllerFakeApi();
    api.fail_list_ai_runners = true;
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    string? said = null;
    string? pulled = null;
    var debug_lines = new Gee.ArrayList<string>();
    int opened = 0;
    panel.said.connect((message) => { said = message; });
    panel.debug_log_requested.connect((line) => { debug_lines.add(line); });
    panel.pull_model_requested.connect((tag) => { pulled = tag; });
    panel.settings_requested.connect(() => { opened++; });

    panel.refresh_settings("p1");
    settle();
    // Nobody is looking, so it is only in the log until the panel is opened.
    assert(said == null && debug_lines.size == 1);
    var window = new Gtk.Window() { child = panel.widget };
    window.present();
    panel.refresh_settings("p1");
    assert(wait_for_condition(() => said != null));
    assert(((!) said).contains("list AI runners failed"));

    var caps = new HolderLinux.AiCapabilitiesInfo(
        true, "", 1, "1.0", "user", new Gee.ArrayList<string>(), strings({"llama3.2:3b"})
    );
    panel.render_status(caps, status(), new Gee.ArrayList<HolderLinux.AiRunnerInfo>());
    panel.settings.model_button.clicked();
    assert(pulled == "llama3.2:3b");
    ((!) find_button_with_label(panel.widget, "Set Up the Assistant…")).clicked();
    assert(opened == 1);
    window.destroy();
}

private void test_it_asks_to_be_set_up_only_when_nobody_can_answer() {
    var api = new FakePlanTargetApi();
    api.connected = false;
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider("chadjeopardy", "ChadJeopardy", false, false, "", ""));
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    var window = new Gtk.Window() { child = panel.widget };
    window.present();
    var set_up = (!) find_button_with_label(panel.widget, "Set Up the Assistant…");
    var send = (!) find_button_with_label(panel.widget, "Send");
    var none = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    none.add(runner("auto-local", "Local Ollama", true, {}));
    // Not before it's known that there is nobody.
    panel.render_status(capabilities(), status(), none);
    settle();
    assert(!set_up.get_mapped() && send.get_mapped());
    panel.refresh_settings();
    settle();
    assert(set_up.get_mapped() && !send.get_mapped() && !panel_dropdown(panel, 0).get_mapped());
    int minimum;
    panel.widget.measure(Gtk.Orientation.HORIZONTAL, -1, out minimum, null, null, null);
    assert(minimum <= NARROWEST_CONTENT);
    // What was said before can still be read.
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "", "An earlier answer");
    panel.set_send_enabled(true);
    settle();
    assert(set_up.get_mapped() && collect_widget_text(panel.widget) != "" && panel_output_view(panel).get_mapped());
    // A computer that is out of reach was set up, and a model here answers.
    var far = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    far.add(runner("r1", "Studio", false, {}));
    foreach (var runners in new Gee.ArrayList<HolderLinux.AiRunnerInfo>[] { far, two_runners() }) {
        panel.render_status(capabilities(), status(), runners);
        settle();
        assert(!set_up.get_mapped() && send.get_mapped());
    }
    panel.render_status(capabilities(), status(), none);
    api.connected = true;
    panel.refresh_settings();
    settle();
    assert(!set_up.get_mapped() && send.get_mapped());
    window.destroy();
}

private Gee.ArrayList<string> strings(string[] values) {
    var list = new Gee.ArrayList<string>();
    foreach (var value in values) {
        list.add(value);
    }
    return list;
}

private void test_the_run_target_selection_survives_a_status_refresh() {
    var panel = new HolderLinux.AiPanel();
    panel.render_status(capabilities(), status(), two_runners());
    var runner_dropdown = panel_dropdown(panel, 0);
    var model_dropdown = panel_dropdown(panel, 1);
    runner_dropdown.set_selected(1);
    model_dropdown.set_selected(1);
    assert(panel.get_selected_runner_id() == "r2" && panel.get_selected_model_name() == "gpt");

    // The same runners arrive again (the periodic status refresh): the user's choice stays.
    panel.render_status(capabilities(), status(), two_runners());
    assert(panel.get_selected_runner_id() == "r2");
    assert(panel.get_selected_model_name() == "gpt");
    assert(dropdown_item_count(runner_dropdown) == 2);

    // The chosen runner is gone: fall back to the first one, with no model chosen.
    var only_local = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    only_local.add(runner("r1", "Local", true, {"mistral", "llama"}));
    panel.render_status(capabilities(), status(), only_local);
    assert(panel.get_selected_runner_id() == "r1");
    assert(panel.get_selected_model_name() == null);
}

private class TagAssignmentApi : MainControllerFakeApi, HolderLinux.IDelegationApi {
    public HolderLinux.AssignmentPermission grant = new HolderLinux.AssignmentPermission();
    public string revoked = "";
    public int launches = 0;
    public bool first_too_long = false;
    public bool refuse = false;
    public bool lose_answer = false;
    public bool unreachable = false;

    public async HolderLinux.AssignmentPermission? assignment_permission() throws Error {
        if (unreachable) throw new IOError.CONNECTION_REFUSED("Could not connect");
        return grant.status == null || grant.status == "preview" ? null : grant;
    }

    private void set_limits() {
        if (first_too_long) grant.too_long_card_ids = {"c1"};
        grant.max_changes = grant.max_calls = grant.card_ids.length - grant.too_long_card_ids.length;
    }

    public async HolderLinux.AssignmentPermission preview_tags(string project_id, string[] cards, string[] tags,
                                                        string runner_id, string model) throws Error {
        assert(cards.length == (include_card2 ? 2 : 1) && cards[0] == "c1" && tags.length == 1 && tags[0] == "garden");
        grant.project_id = project_id;
        grant.project_name = "Garden";
        grant.runner_id = runner_id;
        grant.model = model;
        grant.account = "API key 1234";
        grant.card_ids = cards;
        grant.tags = tags;
        grant.assignment_id = "once";
        grant.status = "preview";
        grant.confirmation = "token";
        set_limits();
        return grant;
    }

    public async HolderLinux.AssignmentPermission preview_links(string project_id, string[] cards, string target_id,
                                                                string runner_id, string model) throws Error {
        assert(cards.length == (include_created_card ? 2 : 1) && cards[0] == "c1" && target_id == "c2");
        grant.project_id = project_id;
        grant.project_name = "Garden";
        grant.runner_id = runner_id;
        grant.model = model;
        grant.account = "API key 1234";
        grant.card_ids = cards;
        grant.source_titles = {"Peas"};
        if (include_created_card) grant.source_titles = {"Peas", "Roses"};
        grant.target_id = target_id;
        grant.target_title = "Plants";
        grant.kind = HolderLinux.AssignmentKind.LINKS;
        grant.assignment_id = "links";
        grant.status = "preview";
        grant.confirmation = "token";
        set_limits();
        return grant;
    }

    public async HolderLinux.AssignmentPermission preview_summaries(string project_id, string[] cards, string parent_id,
                                                                    string runner_id, string model) throws Error {
        var result = yield preview_links(project_id, cards, parent_id, runner_id, model);
        result.kind = HolderLinux.AssignmentKind.SUMMARIES;
        result.assignment_id = "summaries";
        return result;
    }

    public async HolderLinux.AssignmentPermission run_assignment(HolderLinux.AssignmentPermission grant) throws Error {
        assert(grant.confirmation == "token");
        if (refuse) {
            this.grant.status = "preview";
            throw new IOError.CONNECTION_REFUSED("Could not connect");
        }
        launches++;
        grant.status = "completed";
        grant.processed = grant.card_ids.length;
        grant.calls = grant.changed = 1;
        if (lose_answer) throw new IOError.TIMED_OUT("No answer");
        return grant;
    }

    public async HolderLinux.AssignmentPermission stop_assignment(HolderLinux.AssignmentPermission permission, bool revoke) throws Error {
        if (revoke) revoked = permission.assignment_id;
        grant.status = revoke ? "revoked" : "stopped";
        return grant;
    }
}

private void choose_assignment_runner(HolderLinux.AiPanel panel, TagAssignmentApi api) {
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider("example", "Example", false, false, "", ""));
    api.ai_provider_credentials.add(new HolderLinux.AiProviderCredentialState("example", true, "...1234", 1));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("example", true, 1));
    panel.refresh_settings("home");
    panel.render_status(capabilities(), status(), new Gee.ArrayList<HolderLinux.AiRunnerInfo>());
    settle();
    panel_dropdown(panel, 0).selected = 1;
    assert(panel.get_selected_runner_id() == "key:example");
}

private void choose_assignment(HolderLinux.AiPanel panel, TagAssignmentApi api, string task) {
    choose_assignment_runner(panel, api);
    var action = (!) find_button_with_label(panel.widget, task);
    assert(!action.visible);
    ((!) find_button_with_label(panel.widget, "Delegate")).clicked();
    assert(action.visible && action.sensitive);
    assert(!panel.cloud_notice_seen && api.launches == 0);
    action.clicked();
}

private void exercise_tag_picker(bool too_long, bool mixed) {
    var api = new TagAssignmentApi() { first_too_long = too_long, include_card2 = mixed };
    api.project_tags.add(new HolderLinux.TagCount("garden", 1));
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var window = new Adw.Window() { default_width = 520, default_height = 680, content = panel.widget };
    window.present();
    choose_assignment(panel, api, "Add tags…");
    assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
    var picker = (Adw.AlertDialog) window.get_visible_dialog();
    assert(!picker.get_response_enabled("ok"));
    var tags = (!) find_label_with_prefix(picker, "garden");
    ((Gtk.CheckButton) tags.get_parent()).active = true;
    assert(!picker.get_response_enabled("ok"));
    var note = (!) find_label_with_prefix(picker, "Card 1");
    ((Gtk.CheckButton) note.get_parent()).active = true;
    if (mixed) ((!) source_choice(picker, "Card 2")).active = true;
    assert(picker.get_response_enabled("ok"));
    picker.response("ok");
    assert(wait_for_condition(() => window.get_visible_dialog() != picker &&
                                    window.get_visible_dialog() is Adw.AlertDialog));
    var confirm = (Adw.AlertDialog) window.get_visible_dialog();
    if (too_long && !mixed) {
        check_all_too_long(confirm, window, api, panel);
        return;
    }
    if (mixed) {
        assert(find_label_with_prefix(confirm, "Too long · Card 1") != null);
        assert(find_label_with_prefix(confirm, "Card 2") != null);
        assert(((!) find_label_with_prefix(confirm, "key:example")).label.contains("1 change and 1 model call"));
    }
    assert(find_label_with_prefix(confirm, "The selected cloud provider") != null);
    assert(api.launches == 0 && !panel.cloud_notice_seen);
    confirm.response("ok");
    settle();
    assert(panel.cloud_notice_seen && api.launches == 1);
    assert(!panel.assignments.busy());
    window.destroy();
}

private void check_all_too_long(Adw.AlertDialog confirm, Adw.Window window, TagAssignmentApi api, HolderLinux.AiPanel panel) {
    assert(confirm.heading == "All selected notes are too long");
    assert(!confirm.has_response("ok") && confirm.body.contains("about 4,000 characters"));
    confirm.response("close");
    settle();
    assert(api.launches == 0 && !panel.cloud_notice_seen);
    window.destroy();
}

private Gtk.CheckButton? source_choice(Gtk.Widget widget, string title) {
    if (widget is Gtk.CheckButton && find_label_with_prefix(widget, title) != null)
        return (Gtk.CheckButton) widget;
    for (var child = widget.get_first_child(); child != null; child = child.get_next_sibling()) {
        var found = source_choice(child, title);
        if (found != null) return found;
    }
    return null;
}

private void exercise_destination_picker(bool allow, bool summaries, bool too_long = false) {
    var api = new TagAssignmentApi() {
        include_card2 = true, first_too_long = too_long, include_created_card = too_long && allow
    };
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var window = new Adw.Window() { default_width = 520, default_height = 680, content = panel.widget };
    window.present();
    var kind = summaries ? HolderLinux.AssignmentKind.SUMMARIES : HolderLinux.AssignmentKind.LINKS;
    choose_assignment(panel, api, summaries ? "Create summaries…" : "Add links…");
    assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
    var picker = (Adw.AlertDialog) window.get_visible_dialog();
    var dropdowns = new Gee.ArrayList<Gtk.DropDown>();
    collect_dropdowns(picker, dropdowns);
    var target = dropdowns[0];
    assert(target.selected == 0);
    assert(target.enable_search && target.expression != null);
    var filter = new Gtk.StringFilter(target.expression) { match_mode = target.search_match_mode, search = "rd 2" };
    assert(!filter.match(target.model.get_item(1)));
    assert(filter.match(target.model.get_item(2)));
    var source = (!) source_choice(picker, "Card 1");
    source.active = true;
    assert(!picker.get_response_enabled("ok"));
    target.selected = 1;
    assert(!source.active && !source.sensitive);
    target.selected = 2;
    source.active = true;
    if (api.include_created_card) ((!) source_choice(picker, "Untitled")).active = true;
    assert(picker.get_response_enabled("ok"));
    picker.response("ok");
    assert(wait_for_condition(() => window.get_visible_dialog() != picker &&
                                    window.get_visible_dialog() is Adw.AlertDialog));
    var confirm = (Adw.AlertDialog) window.get_visible_dialog();
    if (too_long && !allow) {
        check_all_too_long(confirm, window, api, panel);
        return;
    }
    string disclosure = ((!) find_label_with_prefix(confirm, "The selected cloud provider")).label;
    assert(disclosure.contains("destination title") == !summaries);
    if (summaries) {
        assert(disclosure.contains("source title and body, one note at a time"));
        assert(((!) find_label_with_prefix(confirm, "key:example")).label.contains("under this parent only"));
        assert(((!) find_label_with_prefix(confirm, "key:example")).label.contains("1 new card and 1 model call"));
        assert(find_label_with_prefix(confirm, "Holder names each card") != null);
    }
    assert(((!) find_label_with_prefix(confirm, "key:example")).label.contains("“Plants” · c2"));
    if (too_long) {
        assert(confirm.body.contains("One note is too long and will be skipped."));
        assert(find_label_with_prefix(confirm, "Too long · “Peas” · c1") != null);
        assert(find_label_with_prefix(confirm, "“Roses” · c-created") != null);
    } else assert(find_label_with_prefix(confirm, "“Peas” · c1") != null);
    assert(api.launches == 0 && !panel.cloud_notice_seen);
    confirm.response(allow ? "ok" : "cancel");
    settle();
    assert(api.launches == (allow ? 1 : 0) && panel.cloud_notice_seen == allow);
    if (allow) {
        assert(api.grant.kind == kind && api.grant.target_id == "c2");
        var inspect = (!) find_button_with_label(panel.widget, "Inspect changes");
        assert(inspect.visible);
        assert(((!) find_label_with_prefix(panel.widget, "Garden · Completed")).label.contains("1 saved · 1 call"));
        string inspected = "";
        panel.assignments.inspect_requested.connect((project, id) => { inspected = project + "/" + id; });
        inspect.clicked();
        assert(inspected == (summaries ? "home/summaries" : "home/links"));
        assert(api.launches == 1);
        assert(api.grant.card_ids.length == (too_long ? 2 : 1) && api.grant.card_ids[0] == "c1");
    }
    window.destroy();
}

private void test_assignment_permission_survives_project_selection() {
    var api = new TagAssignmentApi();
    api.grant.project_id = "p";
    api.grant.project_name = "Garden";
    api.grant.runner_id = "auto-local";
    api.grant.model = "acorn";
    api.grant.account = "local";
    api.grant.card_ids = {"peas", "rose"};
    api.grant.tags = {"green"};
    api.grant.assignment_id = "task";
    api.grant.status = "running";
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("other");
    var group = panel.settings.page;
    panel.assignments.refresh.begin();
    settle();
    assert(panel.assignments.busy());
    assert(((!) find_button_with_label(panel.widget, "Stop")).visible);
    assert(!((!) find_button_with_label(panel.widget, "Add tags…")).sensitive);
    var revoke = (!) find_button_with_label(group, "Revoke");
    assert(revoke.visible);
    revoke.clicked();
    settle();
    assert(api.revoked == "task" && !panel.assignments.busy() && !revoke.visible);
    var inspect = (!) find_button_with_label(panel.widget, "Inspect changes");
    assert(!inspect.visible);
    assert(find_label_with_prefix(panel.widget, "Open “Garden”") != null);
    int inspections = 0;
    panel.assignments.inspect_requested.connect((project, assignment) => {
        assert(project == "p" && assignment == "task");
        inspections++;
    });
    inspect.clicked();
    assert(inspections == 0);
    panel.set_access_project("p");
    assert(inspect.visible);
    inspect.clicked();
    assert(inspections == 1 && api.launches == 0 && !panel.cloud_notice_seen);
    api.grant.status = "locked";
    panel.assignments.refresh.begin();
    settle();
    assert(!inspect.visible);
    inspect.clicked();
    assert(inspections == 1);
}

private class AssignmentListApi : TagAssignmentApi, HolderLinux.IAssignmentHistoryApi {
    public int reads;
    public bool hold;
    public bool fail;
    public bool repeat;
    public bool undone;
    private SourceFunc? resume;

    public async HolderLinux.AssignmentUndo undo_assignment(string project_id, string assignment_id,
            string[] saves, string preview, string[] trash) throws Error {
        assert_not_reached();
    }

    public void finish_page() {
        assert(resume != null);
        resume();
    }

    public async HolderLinux.AssignmentPage list_assignments(string project_id, string cursor = "") throws Error {
        reads++;
        if (hold) {
            hold = false;
            resume = list_assignments.callback;
            yield;
        }
        if (fail) throw new IOError.FAILED("offline");
        if (project_id == "other") return new HolderLinux.AssignmentPage({}, "");
        assert(project_id == "garden");
        if (cursor == "older") {
            var links = new HolderLinux.AssistantAssignment("link-id", "Local model", "sam", 21, {
                new HolderLinux.AssignmentChange("link", "a", "b", "review", "", "", "")
            });
            links.delegation_status = "stopped";
            if (repeat) return new HolderLinux.AssignmentPage({ links, links }, "older");
            return new HolderLinux.AssignmentPage({ links }, "");
        }
        assert(cursor == "");
        var tags = new HolderLinux.AssistantAssignment("job", "On device / acorn", "sam", 24, {
            new HolderLinux.AssignmentChange("tag", "a", "", "added", "tag-commit",
                undone ? "undone" : "", undone ? "undo-commit" : "")
        });
        tags.delegation_status = grant.status ?? "completed";
        var plan = new HolderLinux.AssistantAssignment("plan-id", "Model <two>", "sam", 22, {
            new HolderLinux.AssignmentChange("edit", "b", "", "updated", "edit-commit", "", "")
        });
        return new HolderLinux.AssignmentPage({ tags, plan }, "older");
    }
}

private void test_assignments_without_a_conversation() {
    var panel = new HolderLinux.AiPanel();
    var api = new AssignmentListApi();
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    panel.set_api_client(api);
    panel.set_access_project("garden");
    window.present();
    settle();
    assert(api.reads == 0);
    var stack = (!) find_pages_stack(panel.widget);
    var list = (!) stack.get_child_by_name("assignments");
    stack.visible_child = list;
    assert(wait_for_condition(() => find_label_with_prefix(list, "Add tags ·") != null));
    assert(api.reads == 1 && collect_widget_text(list).contains("Model <two>"));
    assert(collect_widget_text(list).contains("Completed · 1 of 1 saved"));
    check_pages_fit(panel.widget);
    panel.status_refresh_requested.connect(() => assert_not_reached());
    var refresh = (!) find_button_with_tooltip(panel.widget, "Refresh Intelligence status");
    refresh.clicked();
    assert(wait_for_condition(() => api.reads == 2 && find_label_with_prefix(list, "Add tags ·") != null));
    var older = (!) find_button_with_label(list, "Load older assignments");
    assert(older.visible);
    api.fail = true;
    older.clicked();
    assert(wait_for_condition(() => older.sensitive));
    assert(collect_widget_text(list).contains("Couldn’t load older"));
    assert(find_label_with_prefix(list, "Reviewed plan ·") != null);
    api.fail = false;
    api.repeat = true;
    older.clicked();
    assert(wait_for_condition(() => !older.visible));
    assert(collect_widget_text(list).contains("1 left for review"));
    assert(collect_widget_text(list).contains("Couldn’t load more"));
    assert(collect_widget_text(list).split("Add links ·").length == 2);
    var title = (!) find_label_with_prefix(list, "Add links ·");
    var previous = (Adw.ActionRow) title.get_ancestor(typeof(Adw.ActionRow));
    var inspected = "";
    panel.assignments.inspect_requested.connect((project, id) => { inspected = project + "/" + id; });
    previous.activated();
    assert(inspected == "garden/link-id");
    inspected = "";
    api.undone = true;
    panel.assignment_undone("garden");
    assert(wait_for_condition(() => collect_widget_text(list).contains("1 undone")));
    previous.activated();
    assert(inspected == "");
    api.hold = true;
    older.clicked();
    panel.set_access_project("other");
    api.finish_page();
    assert(wait_for_condition(() => collect_widget_text(list).contains("No assignments recorded")));
    assert(find_label_with_prefix(list, "Add links ·") == null);
    assert(find_label_with_prefix(list, "Add tags ·") == null);

    api.hold = true;
    panel.set_access_project("garden");
    stack.visible_child_name = "assistant";
    api.finish_page();
    assert(find_label_with_prefix(list, "Add tags ·") == null);
    stack.visible_child = list;
    assert(wait_for_condition(() => find_label_with_prefix(list, "Add tags ·") != null));
    panel.set_api_client(null);
    assert(find_label_with_prefix(list, "Add tags ·") == null);
    assert(api.launches == 0 && !panel.cloud_notice_seen);
    window.destroy();
}

private void test_live_assignment_uses_one_set_of_controls() {
    var api = new AssignmentListApi();
    api.grant.project_id = "garden";
    api.grant.project_name = "Garden";
    api.grant.runner_id = "auto-local";
    api.grant.model = "acorn";
    api.grant.account = "local";
    api.grant.card_ids = {"peas", "rose"};
    api.grant.tags = {"garden"};
    api.grant.assignment_id = "job";
    api.grant.status = "running";
    api.grant.max_calls = api.grant.max_changes = 2;
    api.grant.confirmation = "token";
    api.grant.expires_at = new DateTime.now_utc().to_unix() + 600;
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("garden");
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    window.present();
    var stack = (!) find_pages_stack(panel.widget);
    var list = (!) stack.get_child_by_name("assignments");
    stack.visible_child = list;
    var stop = (!) find_button_with_label(panel.widget, "Stop");
    var resume = (!) find_button_with_label(panel.widget, "Resume…");
    assert(wait_for_condition(() => stop.get_mapped() && find_label_with_prefix(list, "Reviewed plan ·") != null));
    assert(find_label_with_prefix(list, "Add tags ·") == null);
    assert(!resume.is_visible());
    var reads = api.reads;
    api.grant.processed = 1;
    api.grant.status = "locked";
    panel.assignments.refresh.begin();
    assert(wait_for_condition(() => resume.is_visible()));
    assert(api.reads == reads && api.launches == 0);
    assert(collect_widget_text(panel.widget).contains("Paused by a Git lock · 1 of 2 checked"));
    panel.set_access_project("other");
    assert(!stop.is_visible() && !resume.is_visible());
    panel.set_access_project("garden");
    assert(wait_for_condition(() => resume.get_mapped()));
    resume.clicked();
    assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
    var dialog = (Adw.AlertDialog) window.get_visible_dialog();
    assert(dialog.heading == "Resume this assignment?" && api.launches == 0);
    dialog.response("cancel");
    settle();
    assert(api.launches == 0 && resume.is_visible());
    stop.clicked();
    assert(wait_for_condition(() => find_label_with_prefix(list, "Add tags ·") != null));
    assert(collect_widget_text(list).contains("Stopped · 1 of 1 saved"));
    assert(!stop.is_visible() && !resume.is_visible() && api.launches == 0);
    window.destroy();
}

private class FakePlanTargetApi : TagAssignmentApi, HolderLinux.IAiProviderSessionApi,
                                  HolderLinux.IAiCloudAccessApi, HolderLinux.IAiCardDecisionApi {
    public async Json.Array decide_ai_plan(string run_id, string body) throws Error {
        assert_not_reached();
    }

    public async Json.Array decide_ai_connections(string run_id, string body) throws Error {
        assert_not_reached();
    }

    public async Json.Array decide_ai_edit(string run_id, string body) throws Error {
        assert_not_reached();
    }

    public async Json.Array decide_ai_cards(string run_id, string body) throws Error {
        assert_not_reached();
    }

    public string? blocked_project = null;
    public bool allowed = true;
    public bool fail_access = false;

    public async HolderLinux.AiCloudAccess get_ai_cloud_access() throws Error {
        if (fail_access) throw new IOError.FAILED("offline");
        var own = new Gee.HashMap<string, bool>();
        if (blocked_project != null) own[(!) blocked_project] = false;
        return new HolderLinux.AiCloudAccess(allowed, own);
    }

    public async HolderLinux.AiCloudAccess set_ai_cloud_access(string? project_id, bool? allow) throws Error {
        assert(project_id == null);
        allowed = (!) allow;
        return yield get_ai_cloud_access();
    }

    public bool connected = true;
    public bool fail_models = false;

    public async Gee.ArrayList<HolderLinux.AiProviderAccount> list_provider_accounts(string provider) throws Error {
        var accounts = new Gee.ArrayList<HolderLinux.AiProviderAccount>();
        if (connected) {
            accounts.add(new HolderLinux.AiProviderAccount("account", "person@example.test", true, true, false));
        }
        return accounts;
    }

    public async Gee.ArrayList<string> list_provider_plan_models(string provider) throws Error {
        if (fail_models) throw new IOError.FAILED("offline");
        return strings({ "gpt-one", "gpt-two" });
    }

    public async HolderLinux.AiProviderSignIn start_provider_sign_in(string provider, string? account,
                                                                     string? mode) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }

    public async HolderLinux.AiProviderSignIn get_provider_sign_in(string provider, string attempt) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }

    public async HolderLinux.AiProviderSignIn cancel_provider_sign_in(string provider, string attempt) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }

    public async Gee.ArrayList<HolderLinux.AiProviderAccount> select_provider_account(string provider,
                                                                                     string account) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }

    public async HolderLinux.AiProviderDisconnect disconnect_provider_account(string provider,
                                                                              string account) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
}

private void test_cloud_notice_and_project_block() {
    var api = new FakePlanTargetApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "chadjeopardy", "ChadJeopardy", false, false, "", ""
    ));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy-plan", true, 1));
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_settings("work");
    panel.render_status(capabilities(), status(), new Gee.ArrayList<HolderLinux.AiRunnerInfo>());
    settle();
    var send = (!) find_button_with_label(panel.widget, "Send");
    var runner = panel_dropdown(panel, 0);
    assert(panel.get_selected_runner_id() == null && !send.sensitive);
    runner.set_selected(1);
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN && send.sensitive);
    panel.render_status(capabilities(), status(), two_runners());
    // In the results box, with a line for each thing that is shared.
    var output = panel_output_view(panel).buffer;
    assert(output.text.has_prefix("You’re using ChatGPT"));
    foreach (var shared in new string[] {
        "• your prompt and up to eight recent messages from this chat\n", "• which card is open\n",
        "cards, people, meetings, promises, file names and change dates\n", "• the cards that Plan and Delegate work on"
    }) assert(output.text.contains(shared));
    // It stays below what is said, and only once.
    var earlier = new HolderLinux.AiTranscript();
    earlier.add(HolderLinux.AiMessageKind.PROMPT, "", "Earlier");
    panel.show_transcript(earlier);
    assert(output.text.has_prefix("Earlier\n\nYou’re using ChatGPT"));
    panel.append_output(HolderLinux.AiMessageKind.REPLY, "", "Hel");
    panel.append_output_chunk("lo");
    assert(output.text.has_prefix("Earlier\n\nHello\n\nYou’re using ChatGPT"));
    panel.show_transcript(new HolderLinux.AiTranscript());
    assert(output.text.has_prefix("You’re using ChatGPT"));
    var blocked = (!) find_label_with_prefix(panel.widget, "Online services are turned off for this project");
    assert(!blocked.visible);
    var edit = (!) find_button_with_label(panel.widget, "Suggest edit");
    var plan = (!) find_button_with_label(panel.widget, "Plan changes");
    int plans = 0;
    panel.plan_requested.connect(() => { plans++; });
    var connections = (!) find_button_with_label(panel.widget, "Suggest tags and links");
    int connection_requests = 0;
    panel.connections_requested.connect(() => { connection_requests++; });
    int edit_requests = 0;
    panel.edit_requested.connect(() => { edit_requests++; });
    var draft = (!) find_button_with_label(panel.widget, "Draft cards");
    assert(!draft.visible && draft.sensitive);
    int draft_requests = 0;
    panel.draft_requested.connect(() => { draft_requests++; });
    assert(!panel.cloud_notice_seen && send.sensitive);
    int sends = 0;
    panel.send_requested.connect(() => { sends++; });
    panel_prompt_view(panel).buffer.text = "Find my notes";
    var planning = (!) find_button_with_label(panel.widget, "Plan");
    var delegate_task = (!) find_button_with_label(panel.widget, "Delegate");
    var links = (!) find_button_with_label(panel.widget, "Add links…");
    planning.clicked();
    delegate_task.clicked();
    assert(!links.sensitive); // A subscription needs a named model.
    panel_dropdown(panel, 1).selected = 1;
    assert(links.sensitive && !panel.cloud_notice_seen && output.text.length > 0);
    panel_dropdown(panel, 1).selected = 0;
    assert(!links.sensitive);
    panel_dropdown(panel, 1).selected = 1;
    ((!) find_button_with_label(panel.widget, "Ask")).clicked();
    send.clicked();
    assert(panel.cloud_notice_seen && output.text == "" && sends == 1);

    planning.clicked();
    assert(draft.visible && draft.sensitive && !send.visible);
    // From the project's settings.
    api.blocked_project = "work";
    panel.check_access();
    settle();
    assert(!send.sensitive && !draft.sensitive);
    draft.clicked();
    assert(draft_requests == 0);
    edit.clicked();
    assert(!edit.sensitive && edit_requests == 0);
    connections.clicked();
    assert(!connections.sensitive && connection_requests == 0);
    plan.clicked();
    assert(!plan.sensitive && plans == 0);
    assert(blocked.visible && output.text == "");
    delegate_task.clicked();
    assert(links.visible && !links.sensitive);
    ((!) find_button_with_label(panel.widget, "Ask")).clicked();
    send.clicked();
    assert(sends == 1);
    runner.set_selected(0);
    assert(send.sensitive && !blocked.visible && output.text == "");
    runner.set_selected(2);
    panel.set_access_project("home");
    settle();
    assert(send.sensitive && !blocked.visible && output.text == "");
    panel.set_access_project("work");
    settle();
    assert(!send.sensitive);
    // From Preferences.
    api.blocked_project = null;
    panel.settings.never_row.active = true;
    settle();
    assert(!api.allowed && !send.sensitive);
    panel.settings.never_row.active = false;
    settle();
    assert(api.allowed && send.sensitive && !blocked.visible && output.text == "");
    planning.clicked();
    draft.clicked();
    assert(draft_requests == 1 && sends == 1);
    edit.clicked();
    assert(edit_requests == 1);
    connections.clicked();
    assert(connection_requests == 1);
    plan.clicked();
    assert(plans == 1);

    api.fail_access = true;
    string? said = null;
    panel.said.connect((message) => { said = message; });
    panel.check_access();
    settle();
    assert(!send.sensitive && said == null);
    var window = new Gtk.Window() { child = panel.widget };
    window.present();
    panel.check_access();
    settle();
    assert(!send.sensitive && ((!) said).contains("Couldn't check whether online services may be used"));
    window.destroy();
    api.fail_access = false;
    panel.refresh_settings("work");
    settle();
    assert(send.sensitive);
}

private void test_composer_modes_keep_the_prompt_and_wait_for_an_action() {
    var panel = new HolderLinux.AiPanel();
    var api = new FakePlanTargetApi();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(runner("auto-local", "On this device", true, { "acorn" }));
    panel.render_status(capabilities(), status(), runners);
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    window.present();
    settle();
    var ask = (Gtk.ToggleButton) find_button_with_label(panel.widget, "Ask");
    var plan = (!) find_button_with_label(panel.widget, "Plan");
    var delegate_task = (!) find_button_with_label(panel.widget, "Delegate");
    var send = (!) find_button_with_label(panel.widget, "Send");
    var propose = (!) find_button_with_label(panel.widget, "Plan changes");
    var edit = (!) find_button_with_label(panel.widget, "Suggest edit");
    var tasks = (!) find_button_with_label(panel.widget, "Add tags…");
    var prompt = panel_prompt_view(panel);
    int sends = 0, plans = 0, edits = 0;
    panel.send_requested.connect(() => { sends++; });
    panel.plan_requested.connect(() => { plans++; });
    panel.edit_requested.connect(() => { edits++; });
    assert(ask.active && send.visible && !propose.visible && !tasks.visible);
    panel.set_prompt_text("Organise the garden notes");
    plan.clicked();
    assert(prompt.is_visible() && !send.visible && propose.visible && !tasks.visible);
    send.clicked();
    assert(sends == 0 && plans == 0);
    var menu = (Gtk.MenuButton) edit.get_ancestor(typeof(Gtk.MenuButton));
    menu.popup();
    assert(menu.popover.visible && edit.is_visible());
    edit.clicked();
    assert(edits == 1 && !menu.popover.visible);
    panel.set_send_enabled(false);
    propose.clicked();
    assert(!propose.sensitive && plans == 0);
    panel.set_send_enabled(true);
    propose.clicked();
    assert(plans == 1);
    delegate_task.clicked();
    assert(!prompt.is_visible() && tasks.visible && tasks.sensitive && !propose.visible && !send.visible);
    propose.clicked();
    assert(window.get_visible_dialog() == null && api.launches == 0);
    ask.clicked();
    assert(prompt.is_visible() && panel.get_prompt_text() == "Organise the garden notes");
    tasks.clicked();
    assert(window.get_visible_dialog() == null && sends == 0 && plans == 1 && edits == 1);
    plan.clicked();
    panel.set_access_project("other");
    assert(ask.active && !propose.visible && !tasks.visible);
    panel.set_api_client(null);
    assert(!plan.visible && !delegate_task.visible && send.visible);
    window.destroy();
}

private void test_a_connected_chatgpt_plan_is_a_run_target() {
    var api = new FakePlanTargetApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "chadjeopardy", "ChadJeopardy", false, false, "https://setup.example", "https://docs.example"
    ));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy-plan", true, 1));
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    var runner_dropdown = panel_dropdown(panel, 0);
    var model_dropdown = panel_dropdown(panel, 1);

    // The plan loads before the runners here, and must still not become the default.
    panel.refresh_settings();
    settle();
    assert(panel.get_selected_runner_id() == null);
    panel.render_status(capabilities(), status(), two_runners());
    assert(dropdown_item_count(runner_dropdown) == 3);
    assert(panel.get_selected_runner_id() == two_runners()[0].runner_id);

    runner_dropdown.set_selected(2);
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    assert(panel.get_selected_model_name() == null);
    model_dropdown.set_selected(2);
    assert(panel.get_selected_model_name() == "gpt-two");

    // The choice survives a status refresh and a model listing that fails.
    api.fail_models = true;
    panel.render_status(capabilities(), status(), two_runners());
    panel.refresh_settings();
    settle();
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    assert(panel.get_selected_model_name() == "gpt-two");

    // Without the plan it stays the choice, but nothing can be sent until another runner is chosen.
    var send = (!) find_button_with_label(panel.widget, "Send");
    assert(send.get_sensitive());
    api.connected = false;
    panel.refresh_settings();
    settle();
    assert(dropdown_item_count(runner_dropdown) == 3);
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    var shown = (Gtk.StringObject) runner_dropdown.get_selected_item();
    assert(shown.get_string() == "ChatGPT (unavailable)");
    assert(!send.get_sensitive() && send.get_tooltip_text() != null);
    // The end of a run does not switch it back on.
    panel.set_send_enabled(true);
    assert(!send.get_sensitive());
    runner_dropdown.set_selected(0);
    assert(panel.get_selected_runner_id() == two_runners()[0].runner_id);
    assert(send.get_sensitive() && send.get_tooltip_text() == null);
    panel.render_status(capabilities(), status(), two_runners());
    assert(dropdown_item_count(runner_dropdown) == 2);
}

private void test_signing_in_switches_to_chatgpt() {
    var api = new FakePlanTargetApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "chadjeopardy", "ChadJeopardy", false, false, "", ""
    ));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy-plan", true, 1));
    var panel = new HolderLinux.AiPanel();
    string saved = "";
    int said = 0;
    panel.run_target_chosen.connect((runner, model) => { saved = runner + "|" + model; });
    panel.said.connect((message) => {
        assert(message == "The Assistant now uses ChatGPT.");
        said++;
    });
    var before = two_runners()[0];
    panel.restore_run_target(before.runner_id, before.runtime.models[0]);
    panel.set_api_client(api);
    panel.refresh_settings("work");
    settle();
    panel.render_status(capabilities(), status(), two_runners());

    panel.settings.plan_signed_in();
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    assert(saved == HolderLinux.AiRunTarget.CHATGPT_PLAN + "|" && said == 1);

    // Back to the same model as before.
    panel.settings.plan_choice_undone();
    assert(panel.get_selected_runner_id() == before.runner_id);
    assert(panel.get_selected_model_name() == before.runtime.models[0]);
    assert(saved == before.runner_id + "|" + before.runtime.models[0]);

    // Where online services are turned off, it would only stop the Assistant from working.
    api.blocked_project = "work";
    panel.check_access();
    settle();
    panel.settings.plan_signed_in();
    assert(panel.get_selected_runner_id() == before.runner_id && said == 1);
    api.blocked_project = null;
    panel.check_access();
    settle();

    // Signing in again with ChatGPT already chosen keeps the model.
    panel.restore_run_target(HolderLinux.AiRunTarget.CHATGPT_PLAN, "gpt-two");
    panel.settings.plan_signed_in();
    assert(panel.get_selected_model_name() == "gpt-two" && said == 1);
}

private string chosen_runner_label(HolderLinux.AiPanel panel) {
    return ((Gtk.StringObject) panel_dropdown(panel, 0).get_selected_item()).get_string();
}

private void test_saved_api_keys_are_run_targets() {
    var api = new FakePlanTargetApi();
    api.connected = false;
    foreach (var id in new string[] { "chadjeopardy", "mechatropic", "switchyard" }) {
        api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
            id, id == "mechatropic" ? "Mechatropic" : id, false, false, "", ""
        ));
        api.ai_provider_credentials.add(new HolderLinux.AiProviderCredentialState(id, true, "...1234", 1));
        // The last one has a key, but is switched off.
        api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState(id, id != "switchyard", 1));
    }
    var openai = HolderLinux.AiRunTarget.for_api_key("chadjeopardy");
    var mechatropic = HolderLinux.AiRunTarget.for_api_key("mechatropic");
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    var runner_dropdown = panel_dropdown(panel, 0);
    var send = (!) find_button_with_label(panel.widget, "Send");

    // A key is never the default, even when nothing else can run.
    panel.refresh_settings();
    settle();
    assert(panel.get_selected_runner_id() == null);
    panel.render_status(capabilities(), status(), new Gee.ArrayList<HolderLinux.AiRunnerInfo>());
    assert(!send.get_sensitive());
    panel.render_status(capabilities(), status(), two_runners());
    assert(dropdown_item_count(runner_dropdown) == 4);
    assert(panel.get_selected_runner_id() == two_runners()[0].runner_id);
    assert(send.get_sensitive());

    runner_dropdown.set_selected(2);
    assert(panel.get_selected_runner_id() == openai);
    assert(chosen_runner_label(panel) == "OpenAI API key");
    runner_dropdown.set_selected(3);
    assert(panel.get_selected_runner_id() == mechatropic);
    assert(chosen_runner_label(panel) == "Mechatropic API key");
    assert(send.get_sensitive());

    // Switched off or removed, it stays the choice and nothing takes over from it.
    api.ai_provider_settings.clear();
    panel.refresh_settings();
    settle();
    assert(panel.get_selected_runner_id() == mechatropic);
    assert(chosen_runner_label(panel) == "API key (unavailable)");
    assert(!send.get_sensitive());
    assert(((!) send.get_tooltip_text()).contains("API key"));
    runner_dropdown.set_selected(0);
    assert(send.get_sensitive() && send.get_tooltip_text() == null);

    // A saved choice waits for its key to load.
    var restored = new HolderLinux.AiPanel();
    restored.restore_run_target(mechatropic, "");
    restored.set_api_client(api);
    restored.render_status(capabilities(), status(), two_runners());
    var restored_send = (!) find_button_with_label(restored.widget, "Send");
    assert(!restored_send.get_sensitive());
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("mechatropic", true, 2));
    restored.refresh_settings();
    settle();
    assert(chosen_runner_label(restored) == "Mechatropic API key");
    assert(restored_send.get_sensitive());
}

private void test_the_run_target_is_restored_when_it_becomes_available() {
    var api = new FakePlanTargetApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "chadjeopardy", "ChadJeopardy", false, false, "https://setup.example", "https://docs.example"
    ));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy-plan", true, 1));
    var panel = new HolderLinux.AiPanel();
    int choices = 0;
    string chosen = "";
    panel.run_target_chosen.connect((runner_id, model_name) => {
        choices++;
        chosen = runner_id + "/" + model_name;
    });
    panel.restore_run_target(HolderLinux.AiRunTarget.CHATGPT_PLAN, "gpt-two");
    panel.set_api_client(api);

    // No other runner stands in while the plan loads, as that could use an API key instead.
    var send = (!) find_button_with_label(panel.widget, "Send");
    assert(!send.get_sensitive());
    panel.render_status(capabilities(), status(), two_runners());
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    assert(!send.get_sensitive());
    panel.refresh_settings();
    settle();
    assert(send.get_sensitive());
    assert(panel.get_selected_runner_id() == HolderLinux.AiRunTarget.CHATGPT_PLAN);
    assert(panel.get_selected_model_name() == "gpt-two");
    assert(choices == 0);

    panel_dropdown(panel, 0).set_selected(0);
    assert(chosen == "r1/");
    panel_dropdown(panel, 1).set_selected(2);
    assert(chosen == "r1/llama");
    assert(choices == 2);
}

// The narrowest the panel opens is 360 pixels, less its own margins.
private const int NARROWEST_CONTENT = 344;

private void check_pages_fit(Gtk.Widget widget) {
    if (widget is Gtk.Popover) return; // Opens over the window, so the panel does not limit it.
    var scroller = widget as Gtk.ScrolledWindow;
    if (scroller != null) {
        var page = ((!) scroller).get_child();
        if (page is Gtk.Viewport) page = ((Gtk.Viewport) page).get_child();
        if (!(page is Gtk.TextView)) {
            int minimum;
            ((!) page).measure(Gtk.Orientation.HORIZONTAL, -1, out minimum, null, null, null);
            if (minimum > NARROWEST_CONTENT) {
                report_wide_widgets((!) page);
                Test.message("A page needs %d pixels, and has %d", minimum, NARROWEST_CONTENT);
                Test.fail();
            }
        }
    }
    for (var child = widget.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        check_pages_fit((!) child);
    }
}

private void report_wide_widgets(Gtk.Widget widget) {
    int minimum;
    widget.measure(Gtk.Orientation.HORIZONTAL, -1, out minimum, null, null, null);
    if (widget is Gtk.Popover || minimum <= NARROWEST_CONTENT) return;
    Test.message("%s needs %d pixels: %s", widget.get_type().name(), minimum, collect_widget_text(widget));
    for (var child = widget.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        report_wide_widgets((!) child);
    }
}

private void test_every_page_fits_the_narrowest_panel() {
    const string LONG_MODEL = "hf.co/example-publisher/a-very-long-model-name-instruct-GGUF:Q4_K_M";
    var api = new FakePlanTargetApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "chadjeopardy", "ChadJeopardy", false, false, "https://setup.example", "https://docs.example"
    ));
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider(
        "other", "Another provider", false, false, "https://setup.example", "https://docs.example"
    ));
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy-plan", true, 1));
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(runner("r1", "The big computer in the back bedroom", true, { LONG_MODEL, "llama" }));
    api.ai_runners.add_all(runners);
    api.ai_nudges.add(title_nudge());

    var panel = new HolderLinux.AiPanel();
    var window = new Gtk.Window();
    window.set_child(panel.widget);
    window.present();
    panel.set_api_client(api);
    panel.set_thread_title("What should we plant along the north wall of the garden this spring?");
    panel.refresh_settings("p1");
    panel.refresh_nudges("p1", "c1");
    settle();
    var recommended = strings({ LONG_MODEL });
    panel.render_status(new HolderLinux.AiCapabilitiesInfo(true, "", 1, "1.0", "user", strings({ LONG_MODEL }),
                                                           recommended), status(), runners);
    settle();
    // A list measures its rows only once its page has been shown.
    var pages = find_pages_stack(panel.widget);
    foreach (var page in new string[] { "assignments", "assistant" }) {
        ((!) pages).set_visible_child_name(page);
        settle();
        check_pages_fit(panel.widget);
    }
    foreach (var mode in new string[] { "Delegate", "Ask", "Plan" }) {
        ((!) find_button_with_label(panel.widget, mode)).clicked();
        settle();
        check_pages_fit(panel.widget);
    }
    report_wide_widgets(panel.widget);
    int minimum;
    panel.widget.measure(Gtk.Orientation.HORIZONTAL, -1, out minimum, null, null, null);
    assert(minimum <= NARROWEST_CONTENT);

    var project = new HolderLinux.Project("p1", LONG_MODEL, "plain", "/tmp", 1, 1);
    var proposal = new HolderLinux.AiCardProposal("run", project, "thread", LONG_MODEL);
    var reply = "## %s\nSome text".printf(LONG_MODEL);
    assert(proposal.read_reply(reply));
    panel.show_proposal(proposal);
    settle();
    assert(find_button_with_label(panel.widget, "Back to conversation") != null);
    assert(!((!) find_button_with_label(panel.widget, "Plan")).visible);
    assert(!((!) find_button_with_label(panel.widget, "Delegate")).visible);
    var editor = WeakRef(find_button_with_label(panel.widget, "Create 1 card"));
    assert(!((!) find_button_with_label(panel.widget, "Draft cards")).visible);
    check_pages_fit(panel.widget);
    panel.widget.measure(Gtk.Orientation.HORIZONTAL, -1, out minimum, null, null, null);
    assert(minimum <= NARROWEST_CONTENT);
    panel.set_access_project("p2");
    assert(find_button_with_label(panel.widget, "Create 1 card") == null);
    assert(wait_for_condition(() => editor.get() == null));
    window.destroy();
}

private void test_no_runners_means_nothing_to_choose() {
    var panel = new HolderLinux.AiPanel();
    panel.render_status(capabilities(), status(), two_runners());

    panel.render_status(capabilities(), status(), new Gee.ArrayList<HolderLinux.AiRunnerInfo>());

    assert(panel.get_selected_runner_id() == null);
    assert(panel.get_selected_model_name() == null);
    assert(!panel_dropdown(panel, 0).get_sensitive());
    assert(!panel_dropdown(panel, 1).get_sensitive());
    assert(dropdown_item_count(panel_dropdown(panel, 1)) == 1);
}

private void test_a_nudge_that_is_not_a_title_suggestion_shows_its_body() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(summary_nudge());
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);

    panel.refresh_nudges("p1", "c1");

    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Link related cards")));
    assert(collect_widget_text(panel.widget).contains("Remember to link the related cards."));
    assert(find_button_with_label(panel.widget, "Apply") == null);
    assert(find_button_with_label(panel.widget, "Dismiss") != null);
}

private void test_an_older_nudge_load_does_not_overwrite_a_newer_one() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    bool fired = false;
    // While the first request is in flight the answer changes and a second refresh starts.
    api.list_ai_nudges_hook = () => {
        if (fired) {
            return;
        }
        fired = true;
        var newer = new Gee.ArrayList<HolderLinux.AiNudge>();
        newer.add(summary_nudge());
        api.ai_nudges = newer;
        panel.refresh_nudges("p1", "c1");
    };

    panel.refresh_nudges("p1", "c1");

    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Link related cards")));
    settle();
    assert(!collect_widget_text(panel.widget).contains("Suggest a title"));
}

private void test_an_older_failed_nudge_load_is_ignored() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(summary_nudge());
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    var debug_lines = new Gee.ArrayList<string>();
    panel.debug_log_requested.connect((line) => { debug_lines.add(line); });
    bool fired = false;
    api.list_ai_nudges_hook = () => {
        if (fired) {
            return;
        }
        fired = true;
        // The first request will fail, but a newer one has already been started and succeeds.
        panel.refresh_nudges("p1", "c1");
        api.fail_list_ai_nudges = true;
    };

    panel.refresh_nudges("p1", "c1");

    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Link related cards")));
    settle();
    assert(collect_widget_text(panel.widget).contains("Link related cards"));
    foreach (var line in debug_lines) {
        assert(!line.contains("NUDGE_LIST_ERROR"));
    }
}

private void test_removing_the_api_clears_its_nudges() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => collect_widget_text(panel.widget).contains("Suggest a title")));
    var dismiss = find_button_with_label(panel.widget, "Dismiss");
    assert(dismiss != null);
    string? reported = null;
    panel.error_reported.connect((title, details) => { reported = details; });

    panel.set_api_client(null);

    assert(!collect_widget_text(panel.widget).contains("Suggest a title"));
    // A click that was already on its way finds nothing to do.
    ((!) dismiss).clicked();
    settle();
    assert(api.dismiss_ai_nudge_calls == 0);
    assert(reported == null);
}

private void test_a_nudge_load_for_a_replaced_api_is_not_rendered() {
    var old_api = new MainControllerFakeApi();
    old_api.ai_nudges.add(title_nudge());
    var new_api = new MainControllerFakeApi();
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(old_api);
    old_api.list_ai_nudges_hook = () => { panel.set_api_client(new_api); };

    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => old_api.list_ai_nudges_calls == 1));
    settle();

    assert(!collect_widget_text(panel.widget).contains("Suggest a title"));
    // The hook captures the panel and both APIs, and old_api keeps the hook.
    old_api.list_ai_nudges_hook = null;
}

private void test_a_failed_dismissal_is_reported_and_can_be_retried() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());
    api.fail_dismiss_ai_nudge = true;
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => find_button_with_label(panel.widget, "Dismiss") != null));
    var errors = new Gee.ArrayList<string>();
    var debug_lines = new Gee.ArrayList<string>();
    panel.error_reported.connect((title, details) => { errors.add("%s|%s".printf(title, details)); });
    panel.debug_log_requested.connect((line) => { debug_lines.add(line); });
    var dismiss = (!) find_button_with_label(panel.widget, "Dismiss");

    dismiss.clicked();
    assert(!dismiss.get_sensitive());
    assert(wait_for_condition(() => errors.size == 1));

    assert(errors[0] == "Dismiss nudge failed|dismiss nudge failed");
    assert(debug_lines.contains("NUDGE_DISMISS_ERROR dismiss nudge failed"));
    // The nudge is still there, and the button is back so the user can try again.
    assert(dismiss.get_sensitive());
    assert(collect_widget_text(panel.widget).contains("Suggest a title"));
}

private void test_dismiss_is_disabled_while_its_request_is_running() {
    var api = new MainControllerFakeApi();
    api.ai_nudges.add(title_nudge());
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.refresh_nudges("p1", "c1");
    assert(wait_for_condition(() => find_button_with_label(panel.widget, "Dismiss") != null));
    var dismiss = (!) find_button_with_label(panel.widget, "Dismiss");
    assert(dismiss.get_sensitive());

    dismiss.clicked();

    // GTK delivers no further clicks to an insensitive button, so a double click sends one request.
    assert(!dismiss.get_sensitive());
    assert(wait_for_condition(() => api.dismiss_ai_nudge_calls == 1));
    settle();
    assert(api.dismiss_ai_nudge_calls == 1);
}

private Gtk.Stack? find_pages_stack(Gtk.Widget root) {
    var stack = root as Gtk.Stack;
    if (stack != null && stack.get_child_by_name("assignments") != null) {
        return stack;
    }
    for (var child = root.get_first_child(); child != null; child = child.get_next_sibling()) {
        var match = find_pages_stack(child);
        if (match != null) {
            return match;
        }
    }
    return null;
}

private void collect_review_fields(Gtk.Widget root, Gee.ArrayList<Gtk.Entry> titles,
                                   Gee.ArrayList<Gtk.CheckButton> checks, Gee.ArrayList<Gtk.TextView> bodies) {
    if (root is Gtk.Entry) titles.add((Gtk.Entry) root);
    if (root is Gtk.CheckButton) checks.add((Gtk.CheckButton) root);
    if (root is Gtk.TextView) bodies.add((Gtk.TextView) root);
    for (var child = root.get_first_child(); child != null; child = child.get_next_sibling())
        collect_review_fields(child, titles, checks, bodies);
}

private Json.Array connection_results(string card_id, string[] statuses) {
    var results = new Json.Array();
    foreach (var status in statuses) {
        var row = new Json.Object();
        row.set_string_member("card_id", card_id);
        row.set_string_member("status", status);
        results.add_object_element((owned) row);
    }
    return results;
}

private void test_plan_model_replies() {
    var card = new HolderLinux.CardDetail("c", "home", "Growing tomatoes", "Original", 1);
    var source = new HolderLinux.AiCardEdit(card, false, true);
    // Variants from local models, including an exact title on either end.
    var list = new HolderLinux.AiChangePlan(source);
    assert(list.read_reply("""[
["create","A","Tomato varieties","Keep \"red\"],[\"green\"","Reason: separate detail"],
["link","Growing tomatoes","A","Link to varieties"],["tag","A","sowing"],
["edit",
 "Growing tomatoes","Summary","Shorter"],["tag","Growing tomatoes","vegetables",""],
["link","A","Growing tomatoes"]
]"""));
    assert(!list.incomplete && list.selected_count() == 6 && list.problem() == "");
    assert(list.rows[0].content == "Keep \"red\"],[\"green\"");
    assert(list.rows[1].source == "source" && list.rows[1].content == "Summary");
    assert(list.rows[2].source == "source" && list.rows[2].destination == "A");
    assert(list.rows[2].reason == "Link to varieties" && list.rows[3].reason == "");
    assert(list.rows[4].source == "source" && list.rows[4].reason == "");
    assert(list.rows[5].destination == "source");

    var inline = new HolderLinux.AiChangePlan(source);
    assert(inline.read_reply("""["create","A","Peas","Body"],["edit","source","Short"],["link","A","title:Dates"]"""));
    assert(!inline.incomplete && inline.rows.size == 3 && inline.destinations.items[0].name == "Dates");
    var bad = new HolderLinux.AiChangePlan(source);
    assert(bad.read_reply("""["tag","growing tomatoes","case"]
["link","source","Growing tomatoes"]
["create","B","Other","Body",7]
["tag","source","extra","reason","field"]
["edit","source","Truncated
["tag","source","valid"]"""));
    assert(bad.incomplete && bad.rows.size == 1 && bad.rows[0].title == "valid");
    var grouped = new HolderLinux.AiChangePlan(source);
    assert(grouped.read_reply("""[["create","A","First","One"],
[["create","B","Second","Two"],[["link","A","B"]]],["edit","source","Summary"]]"""));
    assert(!grouped.incomplete && grouped.selected_count() == 4 && grouped.replacement.included);
    var cut_short = new HolderLinux.AiChangePlan(source);
    assert(cut_short.read_reply("""[["edit","source","Summary"],[["create","A","Only","One"]]"""));
    assert(cut_short.incomplete && cut_short.selected_count() == 1 && !cut_short.replacement.included);
    var duplicate = new HolderLinux.AiChangePlan(source);
    assert(!duplicate.read_reply("""[["edit","Growing tomatoes","One"],["edit","source","Two"]]"""));
    var many = new HolderLinux.AiChangePlan(source);
    string repeated = "";
    for (int i = 0; i < 17; i++) repeated += "[\"tag\",\"source\",\"one\"],";
    assert(many.read_reply(repeated));
    assert(many.incomplete && many.rows.size == 16);

    var letter = new HolderLinux.AiCardEdit(new HolderLinux.CardDetail("c", "home", "A", "Body", 1));
    var reserved = new HolderLinux.AiChangePlan(letter);
    assert(reserved.read_reply("""[["create","A","New","Text"],["link","source","A"]]"""));
    assert(!reserved.incomplete && reserved.rows[1].destination == "A");
}

private void test_plan_copied_examples() {
    var card = new HolderLinux.CardDetail("c", "home", "Garden", "Original", 1);
    var source = new HolderLinux.AiCardEdit(card, false, true);
    var example = new HolderLinux.AiChangePlan(source);
    assert(!example.read_reply("""["create","A","{new title}","{details moved to the new card}"]
["edit","source","{complete revised text of the original card}"]
["link","source","A","{why these cards belong together}"]"""));
    assert(example.incomplete && example.replacement == null);

    var mixed = new HolderLinux.AiChangePlan(source);
    assert(mixed.read_reply("""["create","A","Watering","Daily \u007bdetails moved to the new card\u007d"]
["create","B","Sowing"," Markdown body "]
["create","C","{new title}","Spring"]
["create","D","Reason","Keep {soil} in this Markdown body"]
["link","source","D","Because {why these cards belong together}"]
["link","source","A","Watering"]
["tag","D","tag-name","Reason"]
["edit","source","Summary"]"""));
    assert(mixed.incomplete && mixed.rows.size == 2 && mixed.selected_count() == 1);
    assert(mixed.rows[0].source == "D" && !mixed.replacement.included);

    var edit = new HolderLinux.AiChangePlan(source);
    assert(!edit.read_reply("""["edit","source","Complete replacement Markdown body"]"""));
    assert(edit.incomplete && edit.replacement == null);
}

private void test_plan_missing_draft_preserves_source() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c", "home", "Notes", "Water daily. Sow in spring.", 1);
    card.revision = "first";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card, false, true));
    assert(proposal.read_reply("""["create","A","Sowing","Sow in spring."]
["create","B","Watering","Water
daily."]
["edit","source","Summary"]
["link","source","B"]"""));
    var plan = (!) proposal.plan;
    assert(plan.incomplete && plan.rows.size == 2 && plan.selected_count() == 1);
    assert(!plan.replacement.included && plan.replacement.content == "Summary");
    plan.rows[0].title = "Spring sowing";
    try {
        var parser = new Json.Parser();
        parser.load_from_data(proposal.decision_body(false));
        var request = parser.get_root().get_object();
        assert(request.get_string_member("before") == "");
        var changes = request.get_array_member("changes");
        assert(changes.get_length() == 1 && changes.get_object_element(0).get_string_member("kind") == "create");
        assert(changes.get_object_element(0).get_boolean_member("edited_by_user"));
    } catch (Error e) {
        assert_not_reached();
    }
}

private HolderLinux.AiCardProposal garden_plan(string reply) {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c1", "home", "Card 1", "Carrots", 1);
    card.revision = "first";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card, false, true));
    assert(proposal.read_reply(reply));
    return proposal;
}

private void test_plan_assignments_are_not_changes() {
    var proposal = garden_plan("""["create","A","Guide","Plant in March"]
["tag","A","spring","Season"]
["link","source","A","Guide"]
["edit","source","Shorter"]
["question","Keep the old dates?"]
["delegate","tags","#garden","source","Other"]
["delegate","links","Card 2","source"]
["delegate","summaries","source","Card 2"]""");
    var plan = (!) proposal.plan;
    assert(!plan.incomplete && plan.rows.size == 4 && plan.selected_count() == 3);
    assert(!plan.replacement.included && plan.assignments.size == 3 && plan.questions.size == 1);
    assert(plan.assignments[0].target == "garden" && plan.assignments[0].notes.size == 2);
    assert(plan.assignments[1].kind == HolderLinux.AssignmentKind.LINKS);
    assert(plan.assignments[2].kind == HolderLinux.AssignmentKind.SUMMARIES);
    var review = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(review, "• Keep the old dates?") != null);
    assert(find_label_with_prefix(review, "Create summaries under “Card 1”") != null);
    try {
        var body = proposal.decision_body(false);
        assert(body.contains("Guide") && body.contains("spring"));
        assert(!body.contains("Shorter") && !body.contains("garden") && !body.contains("delegate"));
        assert(!body.contains("old dates") && !body.contains("Card 2"));
    } catch (Error e) { assert_not_reached(); }

    var unsafe = garden_plan("""["question","Which date?"]
["delegate","edit","source","Other"]
["delegate","tags","garden","A"]
["delegate","summaries","source","source"]
["delegate","links","Target","Note","Note"]
["delegate","tags","{existing tag}","{note title}"]
["delegate","tags","garden",{"card_id":"c1"}]""");
    assert(unsafe.plan.incomplete && unsafe.plan.assignments.is_empty && unsafe.selected_count() == 0);
    var question = new HolderLinux.AiCardReview(unsafe);
    assert(!((!) find_button_with_label(question, "Apply selected (0)")).visible);
    var cards = new Gee.ArrayList<HolderLinux.CardSummary>();
    foreach (var id in new string[] {"c1", "c2"})
        cards.add(new HolderLinux.CardSummary(id, "home", "Same", "", 1, null, 1, 1));
    cards.add(new HolderLinux.CardSummary("foreign", "away", "Elsewhere", "", 1, null, 1, 1));
    assert(plan.assignments[0].match_note(cards, "source") == 0);
    assert(plan.assignments[0].match_note(cards, "Same") == -1);
    assert(plan.assignments[0].match_note(cards, "Elsewhere") == -1);
}

private void test_plan_assignment_confirmation() {
    var api = new TagAssignmentApi() { include_card2 = true };
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    window.present();
    choose_assignment_runner(panel, api);
    var proposal = garden_plan("""["delegate","links","Card 2","Missing note"]""");
    panel.show_proposal(proposal);
    settle();
    var start = (!) find_button_with_label(panel.widget, "Review assignment…");
    assert(start.is_sensitive() && api.launches == 0);
    foreach (bool allow in new bool[] {false, true}) {
        start.clicked();
        start.clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
        var picker = (Adw.AlertDialog) window.get_visible_dialog();
        assert(picker.body.contains("missing or ambiguous") && !picker.get_response_enabled("ok"));
        var card = (!) source_choice(picker, "Card 1");
        assert(!card.active && !((!) source_choice(picker, "Card 2")).sensitive);
        card.active = true;
        assert(picker.get_response_enabled("ok"));
        wait_for_dialog_open_frames(picker);
        ((!) find_button_with_label(picker, "Review permission")).clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() != picker &&
            window.get_visible_dialog() is Adw.AlertDialog));
        var confirm = (Adw.AlertDialog) window.get_visible_dialog();
        assert(confirm.heading == "Allow this assignment once?" && api.launches == 0);
        assert(!proposal.plan.assignments[0].started);
        wait_for_dialog_open_frames(confirm);
        ((!) find_button_with_label(confirm, allow ? "Allow once and start" : "Cancel")).clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() == null));
        settle();
        assert(api.launches == (allow ? 1 : 0) && proposal.plan.assignments[0].started == allow);
    }
    assert(!start.is_sensitive() && !proposal.frozen);
    start.clicked();
    settle();
    assert(window.get_visible_dialog() == null && api.launches == 1);
    window.destroy();
}

private void test_plan_assignment_that_could_not_start() {
    var api = new TagAssignmentApi() { include_card2 = true };
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    window.present();
    choose_assignment_runner(panel, api);
    var proposal = garden_plan("""["delegate","links","Card 2","source"]""");
    var task = proposal.plan.assignments[0];
    panel.show_proposal(proposal);
    settle();
    var start = (!) find_button_with_label(panel.widget, "Review assignment…");
    // Refused, then with no answer although it ran.
    foreach (bool began in new bool[] {false, true}) {
        api.refuse = !began;
        api.lose_answer = began;
        start.clicked();
        foreach (var action in new string[] {"Review permission", "Allow once and start"}) {
            assert(wait_for_condition(() => window.get_visible_dialog() != null &&
                find_button_with_label((!) window.get_visible_dialog(), action) != null));
            var dialog = (!) window.get_visible_dialog();
            wait_for_dialog_open_frames(dialog);
            api.unreachable = action != "Review permission";
            ((!) find_button_with_label(dialog, action)).clicked();
        }
        assert(wait_for_condition(() => window.get_visible_dialog() == null));
        settle();
        // Nobody knows yet, so it can't be started twice.
        assert(task.started && !start.is_sensitive());
        api.unreachable = false;
        if (!began) assert(wait_for_condition(() => !task.started));
        else {
            uint waited = 0;
            Timeout.add(1500, () => { waited = 1; return Source.REMOVE; });
            assert(wait_for_condition(() => waited == 1));
        }
        assert(task.started == began && start.is_sensitive() == !began && api.launches == (began ? 1 : 0));
        assert(start.label == (began ? "Permission confirmed" : "Review assignment…"));
    }
    window.destroy();
}

private void test_plan_assignment_scope() {
    var api = new TagAssignmentApi() { include_card2 = true };
    api.project_tags.add(new HolderLinux.TagCount("garden", 1));
    var panel = new HolderLinux.AiPanel();
    panel.set_api_client(api);
    panel.set_access_project("home");
    var window = new Adw.Window() { default_width = 360, default_height = 680, content = panel.widget };
    window.present();
    choose_assignment_runner(panel, api);
    foreach (var reply in new string[] {
        """["delegate","tags","garden","source","Card 2"]""",
        """["delegate","tags","unavailable","source"]""",
        """["delegate","summaries","Card 2","source"]"""
    }) {
        var proposal = garden_plan(reply);
        panel.show_proposal(proposal);
        settle();
        ((!) find_button_with_label(panel.widget, "Review assignment…")).clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
        var picker = (Adw.AlertDialog) window.get_visible_dialog();
        var first = (!) source_choice(picker, "Card 1");
        var second = (!) source_choice(picker, "Card 2");
        assert(first.active);
        if (reply.contains("summaries")) {
            assert(picker.heading == "Create summary cards" && !second.active && !second.sensitive);
        } else {
            var tag = (!) source_choice(picker, "garden");
            if (reply.contains("unavailable")) {
                assert(!tag.active && !picker.get_response_enabled("ok"));
                assert(picker.body.contains("missing or ambiguous"));
                tag.active = true;
            } else {
                assert(tag.active && second.active);
                second.active = false;
            }
        }
        assert(picker.get_response_enabled("ok"));
        first.active = false;
        assert(!picker.get_response_enabled("ok"));
        wait_for_dialog_open_frames(picker);
        ((!) find_button_with_label(picker, "Cancel")).clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() == null));
        assert(api.launches == 0 && api.grant.status == null && !proposal.plan.assignments[0].started);
    }
    window.destroy();
}

private void test_plan_reviews_one_selection() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c", "home", "Seeds", "Carrots", 1);
    card.revision = "first";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card, false, true));
    var reply = """["link","A","B","See the planting dates"]
["create","A","Peas","Seed | list"]
["edit","source","Sowing notes"]
["create","B","Dates","March\nApril"]
["tag","A","spring","Season"]
["delete","source"]
not a change""";
    assert(proposal.read_reply(reply));
    var plan = (!) proposal.plan;
    assert(plan.incomplete && plan.selected_count() == 4 && plan.problem() == "");
    assert(!plan.replacement.included);
    assert(plan.rows[1].content == "March\nApril");
    var review = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(review, "Some suggestions could not be read. Check for missing text") != null);
    assert(((!) find_button_with_label(review, "Apply selected (4)")).sensitive);
    plan.replacement.included = true;
    assert(((!) find_button_with_label(review, "Apply selected (5)")).sensitive);
    assert(find_label_with_prefix(review, "Link A · Peas → B · Dates") != null);
    plan.rows[1].title = "Schedule";
    assert(find_label_with_prefix(review, "Link A · Peas → B · Schedule") != null);
    plan.rows[1].included = false;
    assert(plan.problem().contains("B · Schedule") && plan.selected_count() == 4);
    assert(!((!) find_button_with_label(review, "Apply selected (4)")).sensitive);
    plan.rows[3].included = false;
    assert(plan.problem() == "" && plan.selected_count() == 3);
    assert(((!) find_button_with_label(review, "Apply selected (3)")).sensitive);
    plan.replacement.content = "Carrots";
    assert(plan.problem() != "");
    plan.replacement.included = false;
    assert(plan.problem() == "");
    try {
        proposal.decision_body(false);
        proposal.receive(connection_results("", {"locked", "not_attempted"}), false);
        var busy = new HolderLinux.AiCardReview(proposal);
        assert(find_button_with_label(busy, "Undo plan") == null);
        proposal.receive(connection_results("new-A", {"created", "locked"}), false);
        var partial = new HolderLinux.AiCardReview(proposal);
        assert(find_label_with_prefix(partial, "1 saved before") != null);
        assert(((!) find_button_with_label(partial, "Retry plan")).sensitive);
        bool undo_requested = false;
        partial.decision_requested.connect((reviewed, undo) => { undo_requested = reviewed == proposal && undo; });
        ((!) find_button_with_label(partial, "Undo plan")).clicked();
        assert(undo_requested);
        proposal.receive(connection_results("new-A", {"created", "added"}), false);
        var saved = new HolderLinux.AiCardReview(proposal);
        assert(((!) find_button_with_label(saved, "Undo plan")).visible);
        proposal.decision_body(true);
        proposal.receive(connection_results("new-A", {"kept", "undone"}), true);
        var reversed = new HolderLinux.AiCardReview(proposal);
        assert(find_label_with_prefix(reversed, "Create A · Peas · Kept") != null);
        assert(find_label_with_prefix(reversed, "Tag A · Peas · #spring · Undone") != null);
        assert(!((!) find_button_with_label(reversed, "Undo plan")).visible);
    } catch (Error e) {
        assert_not_reached();
    }
    var comma = new HolderLinux.AiChangePlan((!) proposal.edit);
    assert(comma.read_reply("[\"create\",\"A\",\"Peas\",\"Keep this comma,\"],\r\n[\"tag\",\"A\",\"green\",\"Colour\"]"));
    assert(!comma.incomplete && comma.selected_count() == 2 && comma.rows[0].content == "Keep this comma,");
    var ambiguous = new HolderLinux.AiChangePlan((!) proposal.edit);
    assert(!ambiguous.read_reply(reply + "\n[\"create\",\"A\",\"Other\",\"Text\"]"));
}

private void test_connection_retry_after_source_change() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c", "home", "Seeds", "Carrots", 1);
    card.revision = "first";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card, true));
    assert(proposal.read_reply("TAG | autumn | Plant this season"));
    try {
        var request = proposal.decision_body(false);
        proposal.receive(connection_results("c", {"locked"}), false);
        var busy = new HolderLinux.AiCardReview(proposal);
        assert(find_label_with_prefix(busy, "Project busy") != null);
        assert(proposal.decision_body(false) == request);
        proposal.receive(connection_results("c", {"changed"}), false);
    } catch (Error e) {
        assert_not_reached();
    }
    var result = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(result, "Skipped · source changed") != null);
    assert(proposal.applied && proposal.connections.added == 0);
    assert(!proposal.connections.locked && !proposal.connections.stale);
}

private void test_connections_show_reasons_and_require_a_destination() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c", "home", "Seeds", "Carrots", 1);
    card.revision = "first";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card, true));
    assert(proposal.read_reply("Here are some suggestions:\nTAG | autumn | Plant this season\nLINK | Bed | Where to sow"));
    var link = proposal.connections.items[1];
    link.included = false;
    foreach (var id in new string[] {"north", "south"}) {
        var target = new HolderLinux.CardDetail(id, "home", "Bed", "Inspect " + id, 1);
        target.revision = id + "-rev";
        link.choices.add(new HolderLinux.AiCardEdit(target));
    }
    var review = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(review, "Some suggestions could not be read") != null);
    assert(find_label_with_prefix(review, "Seeds → Bed") != null);
    assert(find_label_with_prefix(review, "Where to sow") != null);
    assert(find_label_with_prefix(review, "Plant this season") != null);
    var titles = new Gee.ArrayList<Gtk.Entry>();
    var checks = new Gee.ArrayList<Gtk.CheckButton>();
    var bodies = new Gee.ArrayList<Gtk.TextView>();
    collect_review_fields(review, titles, checks, bodies);
    assert(checks.size == 4 && !checks[1].sensitive);
    var apply = find_button_with_label(review, "Apply selected (1)");
    assert(apply != null && apply.sensitive && titles.size == 1);
    titles[0].text = "compost - soil enhancement";
    assert(!apply.sensitive);
    titles[0].text = "abc";
    assert(!apply.sensitive);
    titles[0].text = "garden/compost";
    assert(apply.sensitive && proposal.connections.items[0].name == "garden/compost");
    checks[0].active = false;
    assert(!apply.sensitive);
    checks[3].active = true;
    assert(link.target.card_id == "south" && checks[1].active && apply.sensitive);
    checks[2].active = true;
    assert(link.target.card_id == "north" && !checks[3].active);
    assert(proposal.selected_count() == 1);
    checks[0].active = true;
    bool clicked = false;
    review.decision_requested.connect((p, undo) => { clicked = p == proposal && !undo; });
    apply.clicked();
    assert(clicked);

    try {
        proposal.decision_body(false);
        proposal.receive(connection_results("c", {"uncertain", "not_attempted"}), false);
    } catch (Error e) {
        assert_not_reached();
    }
    var result = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(result, "Could not confirm") != null);
    assert(find_label_with_prefix(result, "Not attempted") != null);
    assert(find_label_with_prefix(result, "Skipped · card unavailable") == null);
}

private void test_edit_comparison_follows_the_reviewed_body() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c1", "home", "Seeds", "Carrots\nPeas", 1);
    card.revision = "v1";
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
    assert(proposal.read_reply("```markdown\nCarrots\nBeans\n```\n"));
    var review = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(review, "Edit in Garden · Seeds") != null);
    assert(find_label_with_prefix(review, "Card c1") != null);
    var titles = new Gee.ArrayList<Gtk.Entry>();
    var checks = new Gee.ArrayList<Gtk.CheckButton>();
    var bodies = new Gee.ArrayList<Gtk.TextView>();
    collect_review_fields(review, titles, checks, bodies);
    assert(bodies.size == 2 && bodies[0].editable && !bodies[1].editable);
    assert(bodies[0].buffer.text == "Carrots\nBeans");
    assert(bodies[1].buffer.text == "  Carrots\n- Peas\n+ Beans\n");
    var apply = (!) find_button_with_label(review, "Apply edit");
    assert(apply.sensitive && titles.is_empty && checks.is_empty);
    bodies[0].buffer.text = "Carrots\nPeas";
    assert(!apply.sensitive);
    bodies[0].buffer.text = "Carrots\nChives";
    assert(bodies[1].buffer.text == "  Carrots\n- Peas\n+ Chives\n");
    assert(apply.sensitive && proposal.cards[0].content == bodies[0].buffer.text);
    bool discarded = false;
    review.dismissed.connect(() => { discarded = true; });
    ((!) find_button_with_label(review, "Discard")).clicked();
    assert(discarded && !proposal.frozen);
}

private void test_review_preserves_code_and_manual_fences() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var card = new HolderLinux.CardDetail("c1", "home", "Example", "Seeds", 1);
    card.revision = "v1";
    var sample = "```markdown\nNew **example**\n```";
    foreach (var reply in new string[] { "```vala\nint i;\n```", sample + "\n\n" + sample }) {
        var draft = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
        assert(draft.read_reply(reply));
        assert(draft.cards[0].content == reply);
    }
    var proposal = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
    assert(proposal.read_reply(sample));
    assert(proposal.cards[0].content == "New **example**");
    proposal.cards[0].content = sample;
    try {
        var parser = new Json.Parser();
        parser.load_from_data(proposal.decision_body(false));
        assert(parser.get_root().get_object().get_string_member("after") == sample);
        assert(parser.get_root().get_object().get_boolean_member("edited_by_user"));
    } catch (Error e) {
        assert_not_reached();
    }
    card.content = "Example\n```vala\nint i;\n```";
    var example = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
    var edited = "Example\n```vala\nint j;\n```\n\n~~~python\nprint(1)\n~~~";
    assert(example.read_reply("```markdown\n" + edited + "\n```"));
    assert(example.cards[0].content == edited);
    var incomplete = "```markdown\nExample\n```vala\nint j;\n```";
    var partial = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
    assert(partial.read_reply(incomplete) && partial.cards[0].content == incomplete);

    card.content = "```markdown\nOld example\n```";
    var code = new HolderLinux.AiCardProposal("r", project, "t", "Local", new HolderLinux.AiCardEdit(card));
    assert(code.read_reply(sample) && code.cards[0].content == sample);
}

private void test_confirmed_results_open_only_in_their_project() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var proposal = new HolderLinux.AiCardProposal("r1", project, "t1", "Local");
    assert(proposal.read_reply("## Seeds\nCarrots"));
    var panel = new HolderLinux.AiPanel();
    panel.set_access_project("home");
    panel.show_proposal(proposal);
    string opened = "";
    panel.card_requested.connect((id) => { opened = id; });
    bool undo_requested = false;
    panel.card_decision_requested.connect((p, undo) => {
        assert(p == proposal);
        if (undo) {
            undo_requested = true;
            return;
        }
        try {
            p.decision_body(false);
            var results = new Json.Array();
            var row = new Json.Object();
            row.set_string_member("card_id", "created-id");
            row.set_string_member("status", "created");
            results.add_object_element((owned) row);
            p.receive(results, false);
            panel.show_proposal(p);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    var back = find_button_with_label(panel.widget, "Back to conversation");
    assert(back != null);
    back.clicked();
    assert(back.label == "Review drafts (1)");
    back.clicked();
    var create = find_button_with_label(panel.widget, "Create 1 card");
    assert(create != null);
    create.clicked();
    assert(wait_for_condition(() => find_button_with_label(panel.widget, "Open Seeds") != null));
    var open = (!) find_button_with_label(panel.widget, "Open Seeds");
    open.clicked();
    assert(opened == "created-id");
    ((!) find_button_with_label(panel.widget, "Undo creation")).clicked();
    assert(undo_requested);
    opened = "";
    panel.set_access_project("elsewhere");
    open.clicked();
    assert(opened == "");
}

private void test_editable_review_and_discard() {
    var project = new HolderLinux.Project("home", "Garden", "plain", "/tmp", 1, 1);
    var proposal = new HolderLinux.AiCardProposal("r1", project, "t1", "Example assistant");
    assert(proposal.read_reply("## A\nAlpha\n## B\nBeta\n## C\nGamma"));
    var view = new HolderLinux.AiCardReview(proposal);
    assert(find_label_with_prefix(view, "New cards in Garden") != null);
    assert(find_label_with_prefix(view, "Proposed by Example assistant") != null);
    var titles = new Gee.ArrayList<Gtk.Entry>();
    var checks = new Gee.ArrayList<Gtk.CheckButton>();
    var bodies = new Gee.ArrayList<Gtk.TextView>();
    collect_review_fields(view, titles, checks, bodies);
    assert(titles.size == 3 && checks.size == 3 && bodies.size == 3);
    int decisions = 0;
    view.decision_requested.connect((p, undo) => {
        assert(p == proposal && !undo);
        decisions++;
    });
    bool discarded = false;
    view.dismissed.connect((p) => discarded = p == proposal);
    var create = (!) find_button_with_label(view, "Create 3 cards");
    titles[0].text = " ";
    assert(!create.sensitive);
    titles[0].text = "First";
    bodies[0].buffer.text = "Edit";
    bodies[0].buffer.insert_at_cursor("ed", -1);
    checks[1].active = false;
    assert(proposal.cards[0].title == "First" && proposal.cards[0].content == "Edited");
    assert(!proposal.cards[1].included && !titles[1].sensitive);
    assert(create.sensitive && create.label == "Create 2 cards");
    assert(decisions == 0);
    ((!) find_button_with_label(view, "Discard")).clicked();
    assert(discarded && decisions == 0);
    create.clicked();
    assert(decisions == 1);
}

public static int main(string[] args) {
    Test.init(ref args);
    fail_on_warnings();
    if (!Gtk.init_check()) {
        stdout.printf("Skipping AI panel view tests: GTK display is unavailable.\n");
        return 0;
    }
    Adw.init();
    var language_dir = Environment.get_variable("HOLDER_MARKDOWN_LANGUAGE_DIR");
    if (language_dir != null) {
        GtkSource.LanguageManager.get_default().prepend_search_path((!) language_dir);
    }
    Adw.init();

    Test.add_func("/holder/ai-panel/plan-model-replies", test_plan_model_replies);
    Test.add_func("/holder/ai-panel/plan-copied-examples", test_plan_copied_examples);
    Test.add_func("/holder/ai-panel/plan-missing-draft", test_plan_missing_draft_preserves_source);
    Test.add_func("/holder/ai-panel/plan-review", test_plan_reviews_one_selection);
    Test.add_func("/holder/ai-panel/plan-assignments", test_plan_assignments_are_not_changes);
    Test.add_func("/holder/ai-panel/plan-confirmation", test_plan_assignment_confirmation);
    Test.add_func("/holder/ai-panel/plan-could-not-start", test_plan_assignment_that_could_not_start);
    Test.add_func("/holder/ai-panel/plan-scope", test_plan_assignment_scope);
    Test.add_func("/holder/ai-panel/connection-review", test_connections_show_reasons_and_require_a_destination);
    Test.add_func("/holder/ai-panel/connection-retry", test_connection_retry_after_source_change);
    Test.add_func("/holder/ai-panel/edit-diff", test_edit_comparison_follows_the_reviewed_body);
    Test.add_func("/holder/ai-panel/edit-fences", test_review_preserves_code_and_manual_fences);
    Test.add_func("/holder/ai-panel/draft-results", test_confirmed_results_open_only_in_their_project);
    Test.add_func("/holder/ai-panel/draft-review", test_editable_review_and_discard);
    Test.add_func("/holder/ai-panel/prompt-output-thread-buttons", test_prompt_output_thread_state_and_buttons);
    Test.add_func("/holder/ai-panel/render-status-runners-models", test_render_status_updates_runner_and_model_selection);
    Test.add_func("/holder/ai-panel/nudges-no-context", test_refresh_nudges_without_context_hides_section);
    Test.add_func("/holder/ai-panel/title-suggestion-apply", test_title_suggestion_nudge_renders_and_applies);
    Test.add_func("/holder/ai-panel/dismiss-nudge", test_dismiss_nudge_calls_api_and_refreshes);
    Test.add_func("/holder/ai-panel/better-nudge-wording", test_refresh_nudges_leaves_unchanged_ones_and_shows_better_wording);
    Test.add_func("/holder/ai-panel/nudge-refresh-failure", test_refresh_nudges_failure_hides_section_and_logs_debug);
    Test.add_func("/holder/ai-panel/card-links", test_only_complete_reply_links_request_cards);
    Test.add_func("/holder/ai-panel/code-links", test_shell_examples_are_not_card_links);
    Test.add_func("/holder/ai-panel/markdown-replies", test_replies_are_highlighted_like_cards);
    Test.add_func("/holder/ai-panel/copy-tab-stop", test_copy_buttons_share_a_tab_stop);
    Test.add_func("/holder/ai-panel/prompt-bubble", test_prompts_have_a_bubble);
    Test.add_func("/holder/ai-panel/bubble-after-switch", test_a_bubble_fits_after_switching_threads);
    Test.add_func("/holder/ai-panel/box-hints", test_empty_boxes_say_what_they_are_for);
    Test.add_func("/holder/ai-panel/settings", test_the_settings_are_loaded_and_their_events_passed_on);
    Test.add_func("/holder/ai-panel/set-up", test_it_asks_to_be_set_up_only_when_nobody_can_answer);
    Test.add_func("/holder/ai-panel/run-target-survives-refresh", test_the_run_target_selection_survives_a_status_refresh);
    Test.add_func("/holder/ai-panel/fits-narrowest-width", test_every_page_fits_the_narrowest_panel);
    Test.add_func("/holder/ai-panel/no-runners", test_no_runners_means_nothing_to_choose);
    Test.add_func("/holder/ai-panel/nudge-body", test_a_nudge_that_is_not_a_title_suggestion_shows_its_body);
    Test.add_func("/holder/ai-panel/nudge-stale-load", test_an_older_nudge_load_does_not_overwrite_a_newer_one);
    Test.add_func("/holder/ai-panel/nudge-stale-failure", test_an_older_failed_nudge_load_is_ignored);
    Test.add_func("/holder/ai-panel/api-removed-clears-nudges", test_removing_the_api_clears_its_nudges);
    Test.add_func("/holder/ai-panel/api-replaced-nudge-load", test_a_nudge_load_for_a_replaced_api_is_not_rendered);
    Test.add_func("/holder/ai-panel/dismiss-failure", test_a_failed_dismissal_is_reported_and_can_be_retried);
    Test.add_func("/holder/ai-panel/dismiss-disabled-in-flight", test_dismiss_is_disabled_while_its_request_is_running);
    Test.add_func("/holder/ai-panel/tag-picker", () => { exercise_tag_picker(false, false); });
    Test.add_func("/holder/ai-panel/tag-picker-mixed", () => { exercise_tag_picker(true, true); });
    Test.add_func("/holder/ai-panel/tag-picker-all-long", () => { exercise_tag_picker(true, false); });
    Test.add_func("/holder/ai-panel/link-picker-mixed", () => { exercise_destination_picker(true, false, true); });
    Test.add_func("/holder/ai-panel/link-picker-all-long", () => { exercise_destination_picker(false, false, true); });
    Test.add_func("/holder/ai-panel/link-picker-confirm", () => { exercise_destination_picker(true, false); });
    Test.add_func("/holder/ai-panel/link-picker-cancel", () => { exercise_destination_picker(false, false); });
    Test.add_func("/holder/ai-panel/summary-picker-all-long", () => { exercise_destination_picker(false, true, true); });
    Test.add_func("/holder/ai-panel/summary-picker-mixed", () => { exercise_destination_picker(true, true, true); });
    Test.add_func("/holder/ai-panel/summary-picker-confirm", () => { exercise_destination_picker(true, true); });
    Test.add_func("/holder/ai-panel/summary-picker-cancel", () => { exercise_destination_picker(false, true); });
    Test.add_func("/holder/ai-panel/tag-permission", test_assignment_permission_survives_project_selection);
    Test.add_func("/holder/ai-panel/assignments", test_assignments_without_a_conversation);
    Test.add_func("/holder/ai-panel/active-assignment", test_live_assignment_uses_one_set_of_controls);
    Test.add_func("/holder/ai-panel/cloud-privacy", test_cloud_notice_and_project_block);
    Test.add_func("/holder/ai-panel/composer", test_composer_modes_keep_the_prompt_and_wait_for_an_action);
    Test.add_func("/holder/ai-panel/chatgpt-plan-target", test_a_connected_chatgpt_plan_is_a_run_target);
    Test.add_func("/holder/ai-panel/sign-in-switches-to-chatgpt", test_signing_in_switches_to_chatgpt);
    Test.add_func("/holder/ai-panel/api-key-targets", test_saved_api_keys_are_run_targets);
    Test.add_func("/holder/ai-panel/run-target-restored", test_the_run_target_is_restored_when_it_becomes_available);
    return Test.run();
}

}
