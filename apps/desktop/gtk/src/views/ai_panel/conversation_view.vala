namespace HolderLinux {

// Draws a bubble behind each prompt. Drawing them under one text view, instead of making a widget for
// each message, lets a selection run across messages.
internal class AiConversationTextView : GtkSource.View {
    private const int EDGE = 8;
    private const int INDENT = 32; // A prompt starts further in than a reply.
    private const int PADDING_X = 10;
    private const int PADDING_Y = 6; // Less than the empty line between messages.
    private const float RADIUS = 12;
    public Gtk.TextTag prompt { get; private set; }
    public Gtk.TextTag detail { get; private set; }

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
        set_editable(false);
        set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        set_vexpand(true);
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
        if (!get_style_context().lookup_color("accent_color", out color)) color = get_color();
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
    private const string CONTEXT_CLASS_PREFIX = "gtksourceview:context-classes:";
    private GtkSource.Buffer shown;
    private GtkSource.Buffer reply;
    private GtkSource.Buffer? cards = null;
    private int reply_offset = 0;
    private bool ends_with_note = false;

    public AiConversationTextView widget { get; private set; }

    public AiConversationView() {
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
    }

    // Uses the card editor's colour scheme, in its light or dark variant to match the panel around it.
    public void follow_scheme_of(GtkSource.Buffer cards) {
        this.cards = cards;
        cards.notify["style-scheme"].connect(update_scheme);
        Adw.StyleManager.get_default().notify["dark"].connect(update_scheme);
        update_scheme();
    }

    private void update_scheme() {
        var scheme = cards != null ? ((!) cards).get_style_scheme() : null;
        if (scheme != null) {
            var variant = ((!) scheme).get_metadata(
                Adw.StyleManager.get_default().dark ? "dark-variant" : "light-variant"
            );
            var match = variant != null ? GtkSource.StyleSchemeManager.get_default().get_scheme((!) variant) : null;
            if (match != null) scheme = match;
        }
        shown.set_style_scheme(scheme);
        reply.set_style_scheme(scheme);
    }

    public void append(AiMessageKind kind, string heading, string text) {
        // Notes in a row belong together.
        var is_note = kind == AiMessageKind.NOTE;
        if (shown.get_char_count() > 0) insert(shown, is_note && ends_with_note ? "\n" : "\n\n");
        ends_with_note = is_note;
        if (heading.length > 0) insert_styled(heading + "\n", widget.detail);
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
    }

    // Adds to the last message, which must be a reply.
    public void append_to_reply(string text) {
        Gtk.TextIter changed;
        reply.get_end_iter(out changed);
        changed.set_line_offset(0); // More text can change the style of its line, but not of earlier ones.
        var from = changed.get_offset();
        insert(shown, text);
        insert(reply, text);
        copy_styles(from);
    }

    public void show(AiTranscript transcript) {
        shown.set_text("", -1);
        foreach (var message in transcript.messages) {
            append(message.kind, message.heading, message.text);
        }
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
            foreach (var tag in start.get_tags()) {
                if (tag.name != null && tag.name.has_prefix(CONTEXT_CLASS_PREFIX)) continue; // Carries no style.
                shown.get_iter_at_offset(out shown_start, reply_offset + start.get_offset());
                shown.get_iter_at_offset(out shown_end, reply_offset + next.get_offset());
                shown.apply_tag(tag, shown_start, shown_end);
            }
            start = next;
        }
    }
}

}
