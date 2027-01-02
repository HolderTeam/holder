namespace HolderLinux {

// Draws a bubble behind each prompt. Drawing them under one text view, instead of making a widget for
// each message, lets a selection run across messages.
internal class AiConversationTextView : GtkSource.View {
    // Deprecated, but Adwaita's own accent colour getter needs libadwaita 1.6.
    [CCode(cname = "gtk_widget_get_style_context", cheader_filename = "gtk/gtk.h")]
    private static extern void* gtk_widget_get_style_context(Gtk.Widget widget);

    [CCode(cname = "gtk_style_context_lookup_color", cheader_filename = "gtk/gtk.h")]
    private static extern bool gtk_style_context_lookup_color(void* context, string name, out Gdk.RGBA color);

    private const int EDGE = 8;
    private const int INDENT = 32; // A prompt starts further in than a reply.
    private const int PADDING_X = 10;
    private const int PADDING_Y = 6; // Less than the empty line between messages.
    private const float RADIUS = 12;
    public Gtk.TextTag prompt { get; private set; }
    public Gtk.TextTag detail { get; private set; }
    public Gtk.TextTag card_link { get; private set; }
    public signal void card_requested(string reference);
    private InternalLinkController links = new InternalLinkController();
    private Gee.ArrayList<Gtk.Button> actions = new Gee.ArrayList<Gtk.Button>();
    private Gee.ArrayList<Gtk.TextChildAnchor> places = new Gee.ArrayList<Gtk.TextChildAnchor>();

    public AiConversationTextView(GtkSource.Buffer conversation) {
        Object(buffer: conversation);
        // GTK measures changed text when it allocates the view, or else only after drawing the layer
        // with the bubbles. Until then the first line can keep the height of the text it replaced.
        conversation.changed.connect(queue_allocate);
    }

    construct {
        prompt = new Gtk.TextTag("holder-prompt") {
            left_margin = EDGE + INDENT + PADDING_X,
            right_margin = EDGE + PADDING_X
        };
        detail = new Gtk.TextTag("holder-message-detail") { scale = 0.85 };
        card_link = new Gtk.TextTag("holder-assistant-card") { underline = Pango.Underline.SINGLE };

        var click = new Gtk.GestureClick() { button = Gdk.BUTTON_PRIMARY };
        click.released.connect((count, x, y) => {
            if (count == 1 && !buffer.has_selection) open_at_point(x, y);
        });
        add_controller(click);
        var keys = new Gtk.EventControllerKey();
        keys.set_propagation_phase(Gtk.PropagationPhase.CAPTURE);
        keys.key_pressed.connect((key, code, state) => open_with_key(key, state) || move_between_actions(key));
        add_controller(keys);
        set_editable(false);
        set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        set_vexpand(true);
    }

    internal void add_action(Gtk.Button action, Gtk.TextChildAnchor place) {
        actions.add(action);
        places.add(place);
    }

    internal void forget_actions() {
        actions.clear();
        places.clear();
    }

    // The replies' buttons share one Tab stop, or a long conversation would put dozens of them before
    // the message box. Tab goes to the newest, and the Up and Down keys move between them.
    public override bool focus(Gtk.DirectionType direction) {
        var on_action = focused_action() >= 0;
        if (direction == Gtk.DirectionType.TAB_FORWARD) {
            if (on_action) return false;
            if (is_focus()) return actions.size > 0 && focus_action(actions.size - 1);
        } else if (direction == Gtk.DirectionType.TAB_BACKWARD) {
            if (on_action) return grab_focus();
            if (is_focus()) return false;
        }
        return base.focus(direction);
    }

    // Without this, the keys would move the text cursor even while a button has the focus.
    internal bool move_between_actions(uint key) {
        var at = focused_action();
        if (at < 0) return false;
        if (key == Gdk.Key.Up || key == Gdk.Key.KP_Up) return focus_action(int.max(at - 1, 0));
        if (key == Gdk.Key.Down || key == Gdk.Key.KP_Down) return focus_action(int.min(at + 1, actions.size - 1));
        return false;
    }

    private int focused_action() {
        for (int i = 0; i < actions.size; i++) {
            if (actions[i].is_focus()) return i;
        }
        return -1;
    }

    private bool focus_action(int index) {
        Gtk.TextIter at;
        buffer.get_iter_at_child_anchor(out at, places[index]);
        var mark = buffer.create_mark(null, at, true); // Unlike an iter, it can be scrolled to before it is laid out.
        scroll_to_mark(mark, 0.2, false, 0, 0);
        buffer.delete_mark(mark);
        return actions[index].grab_focus();
    }

    internal bool open_at_point(double x, double y) {
        int bx, by;
        window_to_buffer_coords(Gtk.TextWindowType.WIDGET, (int) x, (int) y, out bx, out by);
        Gtk.TextIter at;
        return get_iter_at_location(out at, bx, by) && activate_card(at);
    }

    internal bool open_with_key(uint key, Gdk.ModifierType state) {
        if (key != Gdk.Key.Return && key != Gdk.Key.KP_Enter) return false;
        if (!MainKey.held(state) || buffer.has_selection) return false;
        Gtk.TextIter at;
        buffer.get_iter_at_mark(out at, buffer.get_insert());
        if (at.ends_tag(card_link)) at.backward_char();
        return activate_card(at);
    }

    private bool activate_card(Gtk.TextIter at) {
        if (!at.has_tag(card_link)) return false;
        var start = at;
        start.set_line_offset(0);
        var end = at;
        end.forward_to_line_end();
        var line = buffer.get_text(start, end, false);
        var offset = at.get_line_index();
        // The editor resolver expects the cursor after the opening brackets.
        if (line[offset] == '[') offset += line[offset + 1] == '[' ? 2 : 1;
        var target = links.extract_target_from_line(line, offset);
        if (target == null) return false;
        card_requested(target);
        return true;
    }

    public override void css_changed(Gtk.CssStyleChange change) {
        base.css_changed(change);
        var color = get_color();
        color.alpha *= Adw.StyleManager.get_default().high_contrast ? 0.95f : 0.8f;
        if (!detail.foreground_set || !color.equal(detail.foreground_rgba)) detail.foreground_rgba = color;
    }

    public override void snapshot_layer(Gtk.TextViewLayer layer, Gtk.Snapshot snapshot) {
        base.snapshot_layer(layer, snapshot);
        if (layer == Gtk.TextViewLayer.BELOW_TEXT) draw_bubbles(snapshot);
    }

    private void draw_bubbles(Gtk.Snapshot snapshot) {
        Gdk.Rectangle visible;
        get_visible_rect(out visible);
        Gtk.TextIter start;
        get_line_at_y(out start, visible.y - PADDING_Y, null);
        if (start.has_tag(prompt) && !start.starts_tag(prompt)) start.backward_to_tag_toggle(prompt);

        Gdk.RGBA color;
        if (!gtk_style_context_lookup_color(gtk_widget_get_style_context(this), "accent_color", out color)) {
            color = get_color();
        }
        color.alpha = Adw.StyleManager.get_default().high_contrast ? 0.35f : 0.16f;
        while (start.starts_tag(prompt) || start.forward_to_tag_toggle(prompt)) {
            var end = start;
            end.forward_to_tag_toggle(prompt);
            int top;
            int bottom;
            int height;
            get_line_yrange(start, out top, null);
            if (top - PADDING_Y > visible.y + visible.height) return;
            get_line_yrange(end, out bottom, out height);

            var bounds = Graphene.Rect().init(
                EDGE + INDENT, top - PADDING_Y,
                int.max(get_width() - 2 * EDGE - INDENT, 0), bottom + height - top + 2 * PADDING_Y
            );
            var bubble = Gsk.RoundedRect().init_from_rect(bounds, RADIUS);
            snapshot.push_rounded_clip(bubble);
            snapshot.append_color(color, bounds);
            snapshot.pop();
            start = end;
        }
    }
}

// Shows a conversation, with the cards' Markdown highlighting in the replies. Prompts and notes stay
// plain, since a stray "*" or "#" in them is rarely meant as Markdown.
//
// Each reply is highlighted by itself in a hidden buffer, and its styles are copied over. In one
// highlighted buffer, a code block left open would turn every later message into code.
internal class AiConversationView : Object {
    [CCode(cname = "gtk_style_context_add_provider_for_display", cheader_filename = "gtk/gtk.h")]
    private static extern void gtk_style_context_add_provider_for_display(
        Gdk.Display display,
        Gtk.StyleProvider provider,
        uint priority
    );

    private const string CONTEXT_CLASS_PREFIX = "gtksourceview:context-classes:";
    private GtkSource.Buffer shown;
    private GtkSource.Buffer reply;
    private GtkSource.Buffer? cards = null;
    private int reply_offset = 0;
    private MarkdownLinkController markdown = new MarkdownLinkController();
    private bool ends_with_note = false;
    private string notice = "";
    private int notice_offset = -1; // Where the notice starts, or -1 while it isn't shown.
    // Makes a button look like the grey text it sits in, with the size of holder-message-detail. The
    // text view puts a button's bottom edge on the baseline, so the margin lowers it to match.
    private const string INLINE_ACTION_CSS = """
        .holder-inline-action { margin: 0 0 -0.35em 0; }
        .holder-inline-action label { font-size: 0.85em; font-weight: normal; }
        .holder-inline-action > label { opacity: 0.8; }
        .holder-inline-action button {
            padding: 0; border: none; min-height: 0; min-width: 0; border-radius: 3px;
            background: none; box-shadow: none; opacity: 0.8;
        }
        .holder-inline-action button:hover, .holder-inline-action button:focus-visible {
            opacity: 1; text-decoration: underline;
        }
    """;
    private static Gtk.CssProvider? inline_action_style = null;

    public AiConversationTextView widget { get; private set; }
    public bool has_messages { get { return notice_offset < 0 ? shown.get_char_count() > 0 : notice_offset > 0; } }
    public signal void copy_to_card_requested(AiTranscriptMessage reply);

    public AiConversationView() {
        if (inline_action_style == null) {
            inline_action_style = new Gtk.CssProvider();
            ((!) inline_action_style).load_from_string(INLINE_ACTION_CSS);
            gtk_style_context_add_provider_for_display(
                (!) Gdk.Display.get_default(), (!) inline_action_style, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
            );
        }
        // The buffers share their styles, so a new colour scheme changes the copies as well.
        var styles = new Gtk.TextTagTable();
        shown = new GtkSource.Buffer(styles);
        shown.set_highlight_matching_brackets(false);
        reply = new GtkSource.Buffer(styles);
        reply.set_highlight_matching_brackets(false);
        MarkdownHighlighting.apply(reply);
        widget = new AiConversationTextView(shown);
        styles.add(widget.prompt);
        styles.add(widget.detail);
        styles.add(widget.card_link);
    }

    // Uses the card editor's colour scheme, in its light or dark variant to match the panel around it.
    public void follow_scheme_of(GtkSource.Buffer cards) {
        this.cards = cards;
        cards.notify["style-scheme"].connect(update_scheme);
        Adw.StyleManager.get_default().notify["dark"].connect(update_scheme);
        update_scheme();
    }

    private void update_scheme() {
        var scheme = MarkdownHighlighting.matching_app(cards != null ? ((!) cards).get_style_scheme() : null);
        shown.set_style_scheme(scheme);
        reply.set_style_scheme(scheme);
    }

    // A [stored] reply can be copied to a card.
    public void append(AiMessageKind kind, string heading, string text, AiTranscriptMessage? stored = null) {
        hide_notice();
        // Notes in a row belong together.
        var is_note = kind == AiMessageKind.NOTE;
        if (shown.get_char_count() > 0) insert(shown, is_note && ends_with_note ? "\n" : "\n\n");
        ends_with_note = is_note;
        if (heading.length > 0) {
            insert_styled(heading, widget.detail);
            if (stored != null) add_copy_button((!) stored);
            insert(shown, "\n");
        }
        switch (kind) {
            case AiMessageKind.PROMPT:
                insert_styled(text, widget.prompt);
                break;
            case AiMessageKind.REPLY:
                reply.set_text("", -1);
                reply_offset = shown.get_char_count();
                append_to_reply(text);
                break;
            default:
                insert_styled(text, widget.detail);
                break;
        }
        show_notice();
    }

    // Something to read before sending. It stays below the last message, and isn't one itself.
    public void set_notice(string text) {
        if (text == notice) return;
        hide_notice();
        notice = text;
        show_notice();
    }

    private void show_notice() {
        if (notice.length == 0 || notice_offset >= 0) return;
        notice_offset = shown.get_char_count();
        insert_styled(notice_offset > 0 ? "\n\n" + notice : notice, widget.detail);
        // It has to be seen, also below a long conversation.
        Gtk.TextIter end;
        shown.get_end_iter(out end);
        var mark = shown.create_mark(null, end, true);
        widget.scroll_to_mark(mark, 0, false, 0, 0);
        shown.delete_mark(mark);
    }

    private void hide_notice() {
        if (notice_offset < 0) return;
        Gtk.TextIter start;
        Gtk.TextIter end;
        shown.get_iter_at_offset(out start, notice_offset);
        shown.get_end_iter(out end);
        shown.delete(ref start, ref end);
        notice_offset = -1;
    }

    // Adds to the last message, which must be a reply.
    public void append_to_reply(string text) {
        hide_notice();
        Gtk.TextIter changed;
        reply.get_end_iter(out changed);
        changed.set_line_offset(0); // More text can change the style of its line, but not of earlier ones.
        var from = changed.get_offset();
        insert(shown, text);
        insert(reply, text);
        copy_styles(from);
        show_notice();
    }

    public void show(AiTranscript transcript) {
        widget.forget_actions();
        notice_offset = -1;
        shown.set_text("", -1);
        foreach (var message in transcript.messages) {
            append(message.kind, message.heading, message.text, message.message_id.length > 0 ? message : null);
        }
        if (transcript.messages.is_empty) show_notice();
    }

    // Sits in the heading, so it takes no room of its own.
    private void add_copy_button(AiTranscriptMessage reply) {
        Gtk.TextIter end;
        shown.get_end_iter(out end);
        var button = new Gtk.Button.with_label("Copy to card") {
            tooltip_text = "Make a new card from this reply"
        };
        button.add_css_class("flat");
        button.clicked.connect(() => copy_to_card_requested(reply));
        // The dot is part of the widget, so it isn't copied with the text.
        var action = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        action.add_css_class("holder-inline-action");
        action.append(new Gtk.Label(" · "));
        action.append(button);
        var place = shown.create_child_anchor(end);
        widget.add_child_at_anchor(action, place);
        widget.add_action(button, place);
    }

    private void insert_styled(string text, Gtk.TextTag style) {
        var offset = shown.get_char_count();
        insert(shown, text);
        Gtk.TextIter start;
        Gtk.TextIter end;
        shown.get_iter_at_offset(out start, offset);
        shown.get_end_iter(out end);
        shown.apply_tag(style, start, end);
    }

    private static void insert(GtkSource.Buffer buffer, string text) {
        Gtk.TextIter end;
        buffer.get_end_iter(out end);
        buffer.insert(ref end, text, -1);
    }

    private void copy_styles(int from) {
        Gtk.TextIter start;
        Gtk.TextIter end;
        reply.get_iter_at_offset(out start, from);
        reply.get_end_iter(out end);
        reply.ensure_highlight(start, end);

        Gtk.TextIter shown_start;
        Gtk.TextIter shown_end;
        shown.get_iter_at_offset(out shown_start, reply_offset + from);
        shown.get_end_iter(out shown_end);
        shown.remove_all_tags(shown_start, shown_end);
        while (!start.is_end()) {
            var next = start;
            next.forward_to_tag_toggle(null);
            shown.get_iter_at_offset(out shown_start, reply_offset + start.get_offset());
            shown.get_iter_at_offset(out shown_end, reply_offset + next.get_offset());
            foreach (var tag in start.get_tags()) {
                if (tag.name != null && tag.name.has_prefix(CONTEXT_CLASS_PREFIX)) continue; // Carries no style.
                shown.apply_tag(tag, shown_start, shown_end);
            }
            start = next;
        }
        mark_card_links(reply_offset + from);
    }

    // Bold text and headings can hide the Markdown highlighter's wikilink context.
    // Scan only the changed lines of the reply, never prompts or progress notes.
    private void mark_card_links(int offset) {
        Gtk.TextIter start, end;
        shown.get_iter_at_offset(out start, offset);
        shown.get_end_iter(out end);
        var text = shown.get_text(start, end, false);
        if (!text.contains("[[")) return;
        try {
            var pattern = new Regex(InternalLinkController.REFERENCE_PATTERN);
            MatchInfo match;
            if (!pattern.match(text, 0, out match)) return;
            // A fence can start in a previous chunk. Use the whole reply for code
            // detection, without inheriting an unclosed fence from an older message.
            var source = reply.text;
            var changed_byte = source.length - text.length;
            do {
                if (match.fetch(1).strip().length == 0) continue;
                int a, b;
                match.fetch_pos(0, out a, out b);
                if (markdown.is_code_at_byte_offset(source, changed_byte + a)) continue;
                // Regex offsets are bytes, but the Gtk buffer counts characters.
                shown.get_iter_at_offset(out start, offset + text.char_count(a));
                shown.get_iter_at_offset(out end, offset + text.char_count(b));
                shown.apply_tag(widget.card_link, start, end);
            } while (match.next());
        } catch (RegexError e) {
            warning("Cannot highlight card links: %s", e.message);
        }
    }
}

}
