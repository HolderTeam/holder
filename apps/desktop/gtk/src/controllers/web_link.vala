namespace HolderLinux {

// A Markdown link to a web page, [name](address), and where it is or will be in the text.
internal class WebLink : Object {
    private const string LINK_OR_PICTURE = "\\[((?:\\\\.|[^\\[\\]\\\\])*)\\]\\(<?((?:[^()<>\\s]|\\([^()\\s]*\\))*)>?((?:\\s+\"[^\"]*\")?)\\)";

    private const string LINK = "(?<!!)" + LINK_OR_PICTURE;
    private const string PICTURE = "!" + LINK_OR_PICTURE;

    private const string PLAIN_ADDRESS = "<[^\\s<>]+@[^\\s<>]+>|<(?:https?://|mailto:)[^\\s<>]+>|(?:https?://|mailto:|www\\.)[^\\s<>\"']+|" +
        "[a-z0-9.!#$%&*+/=?^_{}~-]+@[a-z0-9-]+(?:\\.[a-z0-9-]+)+";

    public string name { get; private set; default = ""; }
    public string address { get; private set; default = ""; }
    // In characters.
    public int start { get; private set; }
    public int end { get; private set; }
    public bool is_there_already { get; private set; }
    private string title = "";
    private string written_name = "";

    // The link, or the address by itself, that the cursor or what's selected is in; or else a new one made of
    // what's selected.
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
            if (title == "" && Regex.match_simple("^https?://", to, RegexCompileFlags.CASELESS)) return to;
            var email = to.has_prefix("mailto:") ? to.substring("mailto:".length) : "";
            if (title == "" && looks_like_address(email)) return "<%s>".printf(email);
            called = to;
        }
        // As it was written, if it's the same.
        var written = is_there_already && called == name.strip() ? written_name : in_brackets(called);
        return "[%s](%s%s)".printf(written, to, title);
    }

    private static string in_brackets(string name) {
        var safe = name.replace("[", "\\[").replace("]", "\\]");
        // A single one at the end would take the closing bracket with it.
        var end = safe.length;
        while (end > 0 && safe[end - 1] == '\\') end--;
        return (safe.length - end) % 2 == 1 ? safe + "\\" : safe;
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

    // Only in the same paragraph, as no link goes beyond it, so that a long card doesn't take long.
    private bool find_around(string text) {
        var from = text.index_of_nth_char(start);
        var to = text.index_of_nth_char(end);
        var gap = text.substring(0, from).last_index_of("\n\n");
        var paragraph_start = gap < 0 ? 0 : gap + 2;
        var paragraph_end = text.index_of("\n\n", to);
        var paragraph = text.substring(paragraph_start, paragraph_end < 0 ? -1 : paragraph_end - paragraph_start);
        from -= paragraph_start;
        to -= paragraph_start;
        try {
            int first;
            int last;
            if (match_around(new Regex(PICTURE), paragraph, from, to, false, out first, out last) != null) {
                // A link inside would break the picture, so it goes after it.
                start = end = text.char_count(paragraph_start + last);
                return true;
            }
            var link = match_around(new Regex(LINK), paragraph, from, to, false, out first, out last);
            if (link != null) {
                written_name = (!) ((!) link).fetch(1);
                name = written_name.replace("\\[", "[").replace("\\]", "]");
                address = (!) ((!) link).fetch(2);
                title = (!) ((!) link).fetch(3);
                is_there_already = true;
            } else {
                link = match_around(new Regex(PLAIN_ADDRESS, RegexCompileFlags.CASELESS), paragraph, from, to, true, out first, out last);
                if (link == null) return false;
                address = (!) ((!) link).fetch(0);
                if (address.has_prefix("<")) {
                    address = address.substring(1, address.length - 2);
                } else {
                    address = new MarkdownLinkController().trim_trailing_punctuation(address);
                    last = first + address.length;
                    if (to > last) {
                        address = "";
                        return false;
                    }
                }
            }
            start = text.char_count(paragraph_start + first);
            end = start + paragraph.substring(first, last - first).char_count();
            return true;
        } catch (RegexError e) {
            warning("Couldn't look for a link: %s", e.message); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the patterns are fixed
            return false; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the patterns are fixed
        }
    }

    // In bytes. A cursor right before or after a link isn't in it, unless [edges] count.
    private static MatchInfo? match_around(Regex pattern, string text, int from, int to, bool edges,
                                           out int first, out int last) throws RegexError {
        first = last = 0;
        MatchInfo match;
        for (pattern.match(text, 0, out match); match.matches(); match.next()) {
            match.fetch_pos(0, out first, out last);
            if (first > from) break;
            if (to > last || (from == to && !edges && (from == first || to == last))) continue;
            return match;
        }
        return null;
    }

    private static string slice(string text, int start, int end) {
        var from = text.index_of_nth_char(start);
        return text.substring(from, text.index_of_nth_char(end) - from);
    }
}

}
