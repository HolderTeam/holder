namespace HolderLinux {

// Colours the code in a card's fenced blocks, by the word after the fence. Each block is coloured in a
// buffer of its own and its colours are copied, so a block can't affect the text after it, and a
// language is only read when a card uses it.
internal class CodeBlockColours : Object {
    // More than this stays in one colour: some languages take 20 ms for a thousand characters, and the
    // window stands still meanwhile.
    internal const int MAX_BLOCK_CHARS = 20000;
    internal const int MAX_CARD_CHARS = 50000;
    // While somebody types, the colours wait for a pause. A card that opens has them right away.
    internal static uint typing_wait_ms = 300;
    internal static uint wait_ms = 30;

    internal class Block : Object {
        public string word { get; construct; }
        public int first_line { get; construct; }
        // The closing fence.
        public int end_line { get; construct; }

        public Block(string word, int first_line, int end_line) {
            Object(word: word, first_line: first_line, end_line: end_line);
        }
    }

    private class Run {
        public int start;
        public int end;
        public Gtk.TextTag look;
    }

    private class Coloured {
        public Gee.ArrayList<Run> runs = new Gee.ArrayList<Run>();
    }

    // The timer can outlive the buffer.
    private WeakRef buffer_ref;
    private uint waiting = 0;
    private int chars = 0;
    private Gee.HashMap<string, Coloured> known = new Gee.HashMap<string, Coloured>();
    private Gee.HashMap<string, Gtk.TextTag> looks = new Gee.HashMap<string, Gtk.TextTag>();

    // Stays with the buffer for as long as it lives.
    public static void attach(GtkSource.Buffer buffer) {
        if (buffer.get_data<CodeBlockColours>("holder-code-blocks") != null) return;
        buffer.set_data<CodeBlockColours>("holder-code-blocks", new CodeBlockColours(buffer));
    }

    private CodeBlockColours(GtkSource.Buffer buffer) {
        buffer_ref.set(buffer);
        buffer.changed.connect(on_changed);
        buffer.notify["style-scheme"].connect(on_scheme_changed);
        buffer.tag_table.tag_added.connect(keep_on_top);
        colour_in(wait_ms);
    }

    private void on_scheme_changed() {
        known.clear();
        colour_in(wait_ms);
    }

    private void on_changed(Gtk.TextBuffer changed) {
        var before = chars;
        chars = changed.get_char_count();
        colour_in((chars - before).abs() > 1 ? wait_ms : typing_wait_ms);
    }

    private void colour_in(uint ms) {
        if (waiting != 0) Source.remove(waiting);
        // After drawing, so that the window keeps moving.
        waiting = Timeout.add_full(Priority.DEFAULT_IDLE, ms, () => {
            waiting = 0;
            var buffer = buffer_ref.get() as GtkSource.Buffer;
            if (buffer != null) colour((!) buffer);
            return Source.REMOVE;
        });
    }

    private void colour(GtkSource.Buffer buffer) {
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        foreach (var look in looks.values) buffer.remove_tag(look, start, end);
        // A slice counts a picture in the text as a character, as the buffer does.
        var used = new Gee.HashMap<string, Coloured>();
        var left = MAX_CARD_CHARS;
        var has_new = false;
        var unfinished = false;
        foreach (var block in find_blocks(lines_of(buffer))) {
            var language = find_language(block.word);
            if (language == null) continue;
            Gtk.TextIter from;
            Gtk.TextIter to;
            buffer.get_iter_at_line(out from, block.first_line);
            buffer.get_iter_at_line(out to, block.end_line);
            var size = to.get_offset() - from.get_offset();
            if (size > MAX_BLOCK_CHARS || size > left) continue;
            left -= size;
            var code = buffer.get_slice(from, to, true);
            var key = "%s\n%s".printf(((!) language).id, code);
            var coloured = known[key] ?? used[key];
            if (coloured == null) {
                // One new block at a time, as each can take a while.
                if (has_new) {
                    unfinished = true;
                    continue;
                }
                has_new = true;
                coloured = colours_of(buffer, code, (!) language);
            }
            used[key] = coloured;
            foreach (var run in coloured.runs) {
                Gtk.TextIter run_start;
                Gtk.TextIter run_end;
                buffer.get_iter_at_offset(out run_start, from.get_offset() + run.start);
                buffer.get_iter_at_offset(out run_end, from.get_offset() + run.end);
                buffer.apply_tag(run.look, run_start, run_end);
            }
        }
        known = used;
        if (unfinished) colour_in(1);
    }

    // By the buffer's own count, as more than a newline ends a line there.
    private static string[] lines_of(GtkSource.Buffer buffer) {
        var lines = new string[buffer.get_line_count()];
        for (var i = 0; i < lines.length; i++) {
            Gtk.TextIter start;
            buffer.get_iter_at_line(out start, i);
            var end = start;
            if (!end.ends_line()) end.forward_to_line_end();
            lines[i] = buffer.get_slice(start, end, true);
        }
        return lines;
    }

    // The editor makes tags of its own as it goes, and the newest one would win.
    private void keep_on_top(Gtk.TextTag added) {
        var buffer = buffer_ref.get() as GtkSource.Buffer;
        if (buffer == null || looks.values.contains(added)) return;
        var top = ((!) buffer).tag_table.get_size() - 1;
        foreach (var look in looks.values) look.set_priority(top);
    }

    private Coloured colours_of(GtkSource.Buffer buffer, string code, GtkSource.Language language) {
        var coloured = new Coloured();
        var alone = new GtkSource.Buffer.with_language(language);
        alone.style_scheme = buffer.style_scheme;
        alone.set_text(code, -1);
        Gtk.TextIter start;
        Gtk.TextIter end;
        alone.get_bounds(out start, out end);
        alone.ensure_highlight(start, end);
        // What has no colour of its own is plain text, not the one colour of other code blocks.
        var plain = buffer.style_scheme?.get_style("text");
        while (!start.is_end()) {
            var next = start;
            if (!next.forward_to_tag_toggle(null)) next = end;
            var look = look_for(buffer, start.get_tags(), plain);
            if (look != null) {
                coloured.runs.add(new Run() { start = start.get_offset(), end = next.get_offset(), look = (!) look });
            }
            start = next;
        }
        return coloured;
    }

    private Gtk.TextTag? look_for(GtkSource.Buffer buffer, SList<weak Gtk.TextTag> tags, GtkSource.Style? plain) {
        string? colour = plain != null && ((!) plain).foreground_set ? ((!) plain).foreground : null;
        var weight = 0;
        var italic = false;
        // In order of priority, the last one wins.
        foreach (var tag in tags) {
            if (tag.foreground_set) colour = tag.foreground_rgba.to_string();
            if (tag.weight_set) weight = tag.weight;
            if (tag.style_set) italic = tag.style == Pango.Style.ITALIC;
        }
        if (colour == null && weight == 0 && !italic) return null;
        var key = "%s %d %s".printf(colour ?? "", weight, italic.to_string());
        var known_look = looks[key];
        if (known_look != null) return known_look;
        var look = new Gtk.TextTag(null);
        if (colour != null) look.foreground = (!) colour;
        if (weight != 0) look.weight = weight;
        if (italic) look.style = Pango.Style.ITALIC;
        looks[key] = look;
        buffer.tag_table.add(look);
        return look;
    }

    // Only blocks that are closed: one being typed would take in the rest of the card.
    internal static Gee.ArrayList<Block> find_blocks(string[] lines) {
        var blocks = new Gee.ArrayList<Block>();
        for (var i = 0; i < lines.length; i++) {
            var fence = MarkdownFence.opened_by(lines[i]);
            if (fence == "") continue;
            var after_fence = lines[i].strip().substring(fence.length).strip();
            string[] words = after_fence.split_set(" \t{,");
            var word = words.length > 0 ? words[0] : "";
            var opened = i;
            for (i++; i < lines.length; i++) {
                if (MarkdownFence.closes(lines[i], fence)) break;
            }
            if (i < lines.length && word != "" && i > opened + 1) blocks.add(new Block(word, opened + 1, i));
        }
        return blocks;
    }

    // Any name or file ending that the editor's component has, and the few common words it hasn't.
    internal static GtkSource.Language? find_language(string typed) {
        var word = typed.down();
        switch (word) {
            case "python": word = "python3"; break;
            case "javascript": case "node": word = "js"; break;
            case "bash": case "shell": case "zsh": word = "sh"; break;
            case "csharp": case "c#": word = "c-sharp"; break;
            case "golang": word = "go"; break;
            case "dockerfile": word = "docker"; break;
        }
        var languages = GtkSource.LanguageManager.get_default();
        return languages.get_language(word) ?? languages.guess_language("code." + word, null);
    }
}

}
