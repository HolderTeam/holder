namespace HolderLinux {

// Shows a conversation, with the cards' Markdown highlighting in the replies. Prompts, headings and
// System lines stay plain, since a stray "*" or "#" in them is rarely meant as Markdown.
//
// Each reply is highlighted by itself in a hidden buffer, and its styles are copied over. In one
// highlighted buffer, a code block left open would turn every later message into code.
internal class AiConversationView : Object {
    private const string CONTEXT_CLASS_PREFIX = "gtksourceview:context-classes:";
    private GtkSource.Buffer shown;
    private GtkSource.Buffer reply;
    private int reply_offset = 0;

    public GtkSource.View widget { get; private set; }

    public AiConversationView() {
        // The buffers share their styles, so a new colour scheme changes the copies as well.
        var styles = new Gtk.TextTagTable();
        shown = new GtkSource.Buffer(styles);
        shown.set_highlight_matching_brackets(false);
        reply = new GtkSource.Buffer(styles);
        reply.set_highlight_matching_brackets(false);
        MarkdownHighlighting.apply(reply);
        widget = new GtkSource.View.with_buffer(shown);
        widget.set_editable(false);
        widget.set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        widget.set_vexpand(true);
    }

    // Uses the same colour scheme as the card editor, now and when it changes.
    public void follow_scheme_of(GtkSource.Buffer cards) {
        cards.bind_property("style-scheme", shown, "style-scheme", BindingFlags.SYNC_CREATE);
        cards.bind_property("style-scheme", reply, "style-scheme", BindingFlags.SYNC_CREATE);
    }

    public void append(string heading, string text, bool markdown) {
        insert(shown, "%s%s:\n".printf(shown.get_char_count() > 0 ? "\n\n" : "", heading));
        if (!markdown) {
            insert(shown, text);
            return;
        }
        reply.set_text("", -1);
        reply_offset = shown.get_char_count();
        append_to_reply(text);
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
            append(message.heading, message.text, message.markdown);
        }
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
