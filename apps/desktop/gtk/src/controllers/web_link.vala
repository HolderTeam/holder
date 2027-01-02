namespace HolderLinux {

// A Markdown link to a web page, [name](address), and where it is or will be in the text.
internal class WebLink : Object {
    private const string LINK = "(?<!!)\\[((?:\\\\.|[^\\[\\]\\\\])*)\\]\\(<?((?:[^()<>\\s]|\\([^()\\s]*\\))*)>?((?:\\s+\"[^\"]*\")?)\\)";

    public string name { get; private set; default = ""; }
    public string address { get; private set; default = ""; }
    // In characters.
    public int start { get; private set; }
    public int end { get; private set; }
    public bool is_there_already { get; private set; }
    private string title = "";

    // The link that the cursor or what's selected is in, or else a new one made of what's selected.
    public WebLink.at(string text, int start, int end) {
        this.start = start;
        this.end = end;
        if (find_around(text)) return;
        var selected = slice(text, start, end);
        // Without the spaces around it, which stay where they are.
        this.start += selected.char_count() - selected.chug().char_count();
        selected = selected.strip();
        this.end = this.start + selected.char_count();
        if (looks_like_address(selected)) address = selected;
        else name = selected.replace("\n", " ");
    }

    public string markdown(string new_name, string new_address) {
        var to = new_address.strip();
        // One that is there already can lead to something other than a web page.
        if (to != address || !is_there_already) to = complete(to);
        var called = new_name.strip();
        if (called == "") {
            // Holder, like most, makes a link of such an address by itself.
            if (title == "" && Regex.match_simple("^(https?://|mailto:)", to, RegexCompileFlags.CASELESS)) return to;
            called = to;
        }
        return "[%s](%s%s)".printf(called.replace("\\", "\\\\").replace("[", "\\[").replace("]", "\\]"), to, title);
    }

    public static bool looks_like_address(string text) {
        return Regex.match_simple("^((https?://|mailto:|www\\.)\\S+|[^\\s@/]+@[^\\s@/]+\\.[a-z]{2,})$", text,
                                  RegexCompileFlags.CASELESS);
    }

    private static string complete(string address) {
        var whole = address;
        if (!Regex.match_simple("^([a-z][a-z0-9+.-]*://|mailto:|tel:|[#/])", whole, RegexCompileFlags.CASELESS)) {
            whole = (looks_like_address(whole) && whole.contains("@") && !whole.contains("/") ? "mailto:" : "https://") + whole;
        }
        // These would end the link early.
        return whole.replace(" ", "%20").replace("(", "%28").replace(")", "%29").replace("<", "%3C").replace(">", "%3E");
    }

    private bool find_around(string text) {
        try {
            MatchInfo match;
            if (!new Regex(LINK).match(text, 0, out match)) return false;
            do {
                int first;
                int last;
                match.fetch_pos(0, out first, out last);
                var link_start = text.char_count(first);
                var link_end = text.char_count(last);
                var inside = start == end ? start > link_start && end < link_end : start >= link_start && end <= link_end;
                if (!inside) continue;
                start = link_start;
                end = link_end;
                name = new Regex("\\\\([\\[\\]\\\\])").replace((!) match.fetch(1), -1, 0, "\\1");
                address = (!) match.fetch(2);
                title = (!) match.fetch(3);
                is_there_already = true;
                return true;
            } while (match.next());
        } catch (RegexError e) {
            warning("Couldn't look for a link: %s", e.message); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the patterns are fixed
        }
        return false;
    }

    private static string slice(string text, int start, int end) {
        var from = text.index_of_nth_char(start);
        return text.substring(from, text.index_of_nth_char(end) - from);
    }
}

}
