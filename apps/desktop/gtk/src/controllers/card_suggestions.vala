namespace HolderLinux {

// Where a suggestion was found: the matched words, with a little of the text either side.
public class MentionExcerpt : Object {
    public string before { get; construct; }
    public string match { get; construct; }
    public string after { get; construct; }

    public MentionExcerpt(string before, string match, string after) {
        Object(before: before, match: match, after: after);
    }

    public string to_plain() {
        return before + match + after;
    }

    // to_plain() with the matched words in bold: attributes rather than markup, so the text is
    // shown as it is.
    public Pango.AttrList bold_match() {
        var attributes = new Pango.AttrList();
        var bold = Pango.attr_weight_new(Pango.Weight.BOLD);
        bold.start_index = before.length;
        bold.end_index = before.length + match.length;
        attributes.insert((owned) bold);
        return attributes;
    }
}

// A card the open card mentions by title, as "Mentioned here" lists it.
public class CardMention : Object {
    public string card_id { get; construct; }
    public string title { get; construct; }
    public MentionExcerpt? excerpt { get; construct; }
    public string? place { get; construct; }

    public CardMention(string card_id, string title, MentionExcerpt? excerpt, string? place) {
        Object(card_id: card_id, title: title, excerpt: excerpt, place: place);
    }
}

// Text to insert into a card's text, at a UTF-8 byte offset.
public class TagInsertion : Object {
    public int byte_offset { get; construct; }
    public string text { get; construct; }

    public TagInsertion(int byte_offset, string text) {
        Object(byte_offset: byte_offset, text: text);
    }
}

// Whether an answer still being waited for is still wanted.
public delegate bool SuggestionsWanted();

// How suggest_card_connections' answers are asked for and shown, without widgets.
public class CardSuggestionsPresenter : Object {
    private const int INCOMPLETE_RETRIES = 3;
    private const uint INCOMPLETE_RETRY_MS = 500;

    // Suggestions for a card. Core stops early while a save is waiting, and may not have counted
    // a large project yet: it's asked again, a few times, until it has checked everything. The
    // last answer stands.
    public static async CardSuggestions suggest(ICardSuggestionApi api,
                                                string project_id,
                                                string card_id,
                                                string? language,
                                                int limit,
                                                owned SuggestionsWanted wanted) throws Error {
        var found = yield api.suggest_card_connections(project_id, card_id, language, limit);
        for (int i = 0; i < INCOMPLETE_RETRIES && !found.complete && wanted(); i++) {
            Timeout.add(INCOMPLETE_RETRY_MS, () => {
                suggest.callback();
                return Source.REMOVE;
            });
            yield;
            if (wanted()) {
                found = yield api.suggest_card_connections(project_id, card_id, language, limit);
            }
        }
        return found;
    }

    // Whether one of a card's [[links]], given by [targets], names [card], by ID or title as the
    // board reads them.
    public static bool is_linked_in_text(Gee.List<string> targets, CardSummary card) {
        foreach (var target in targets) {
            if (target == card.card_id || target.casefold() == card.title.strip().casefold()) {
                return true;
            }
        }
        return false;
    }

    // The language to read cards in: the primary language, or English when it can't be read.
    public static async string primary_language(Object api) {
        var translation = api as IPrimaryTranslationApi;
        if (translation != null) {
            try {
                return (yield ((!) translation).get_primary_translation_settings()).language;
            } catch (Error e) {
                // Fall back below: suggestions still help in the default language.
            }
        }
        return "en";
    }

    // The words [span] covers in [text], with up to [context] characters either side from the same
    // line, cut between words, so the card's title heading or the next paragraph never runs in. Null when the span doesn't fit the text, as when the card changed
    // since it was matched.
    public static MentionExcerpt? excerpt(string text, PdfSearchRange span, int context = 40) {
        if (!span.fits_utf8(text) || !text.validate()) {
            return null;
        }
        var before = text.substring(0, span.start_byte);
        var match = text.substring(span.start_byte, span.end_byte - span.start_byte);
        var after = text.substring(span.end_byte);
        var line_start = before.last_index_of("\n");
        if (line_start >= 0) {
            before = before.substring(line_start + 1);
        }
        var line_end = after.index_of("\n");
        if (line_end >= 0) {
            after = after.substring(0, line_end);
        }

        var before_chars = before.char_count();
        if (before_chars > context) {
            before = before.substring(before.index_of_nth_char(before_chars - context));
            before = "…" + after_first_space(before);
        }
        if (after.char_count() > context) {
            after = after.substring(0, after.index_of_nth_char(context));
            after = before_last_space(after) + "…";
        }
        return new MentionExcerpt(one_line(before).chug(), one_line(match), one_line(after).chomp());
    }

    // Where a card sits, to tell apart cards with the same title: the titles above it from the
    // top, or "Top level". Null when its place isn't known. [path] ends with the card itself.
    public static string? place(Gee.List<string>? path) {
        if (path == null || path.size == 0) {
            return null;
        }
        if (path.size == 1) {
            return "Top level";
        }
        var parents = new string[0];
        for (int i = 0; i < path.size - 1; i++) {
            var title = path[i].strip();
            parents += title != "" ? title : "Untitled";
        }
        return string.joinv(" › ", parents);
    }

    // The start of a card's own text, to tell it from others with the same title: its first line
    // that isn't blank or its title as a heading, cut between words. Null when it has none.
    public static string? opening(string content, string title, int limit = 60) {
        foreach (var raw in content.split("\n")) {
            var line = raw.strip();
            int hashes = 0;
            while (hashes < line.length && hashes < 6 && line[hashes] == '#') {
                hashes++;
            }
            if (hashes > 0 && hashes < line.length && line[hashes].isspace()) {
                line = line.substring(hashes).strip();
            }
            if (line == "" || line.casefold() == title.strip().casefold()) {
                continue;
            }
            if (line.char_count() <= limit) {
                return line;
            }
            var cut = line.substring(0, line.index_of_nth_char(limit));
            var space = cut.last_index_of_char(' ');
            return (space > 0 ? cut.substring(0, space) : cut).chomp() + "…";
        }
        return null;
    }

    // Where to add [tag] (lower case, no #) to [text], and what to insert there: at the end of the
    // last line, when that holds only tags, or null when it holds this one; else on a line of its
    // own after a blank line. Only core knows whether the rest of the text has the tag. As core's add_card_tag places it, except that the
    // text around it is left exactly as it was: core also rewrites an existing tag line's tags
    // in lower case, one space apart.
    public static TagInsertion? tag_insertion(string text, string tag) {
        int end = text.length;
        while (end > 0 && (text[end - 1] == '\n' || is_line_space(text[end - 1]))) {
            end--;
        }
        if (end == 0) {
            return new TagInsertion(0, "#" + tag);
        }
        var content = text.substring(0, end);
        var line_start = content.last_index_of_char('\n') + 1;
        var last_line = content.substring(line_start);
        if (is_tag_line(last_line)) {
            if (("#" + tag) in last_line.ascii_down().replace("\t", " ").replace("\r", " ").split(" ")) {
                return null;
            }
            return new TagInsertion(end, " #" + tag);
        }
        return new TagInsertion(end, "\n\n#" + tag);
    }

    // Whether [text] ends inside a ``` or ~~~ code block that was never closed: a tag added after
    // it would be code. Errs towards yes: one left open inside a list item really ends with the
    // item, but is counted when it's indented by less than four spaces.
    public static bool ends_in_open_code(string text) {
        char fence = 0;
        int fence_length = 0;
        foreach (var line in text.split("\n")) {
            int start = 0;
            while (start < line.length && line[start] == ' ') {
                start++;
            }
            if (start > 3 || start == line.length || (line[start] != '`' && line[start] != '~')) {
                continue;
            }
            int end = start;
            while (end < line.length && line[end] == line[start]) {
                end++;
            }
            var rest = line.substring(end);
            if (fence == 0) {
                if (end - start >= 3 && (line[start] == '~' || !rest.contains("`"))) {
                    fence = line[start];
                    fence_length = end - start;
                }
            } else if (line[start] == fence && end - start >= fence_length && rest.strip() == "") {
                fence = 0;
            }
        }
        return fence != 0;
    }

    // [text] with [tag] added, as tag_insertion places it.
    public static string with_tag(string text, string tag) {
        var insertion = tag_insertion(text, tag);
        if (insertion == null) {
            return text;
        }
        var at = ((!) insertion).byte_offset;
        return text.substring(0, at) + ((!) insertion).text + text.substring(at);
    }

    private static bool is_line_space(char c) {
        return c == ' ' || c == '\t' || c == '\r';
    }

    private static bool is_tag_char(char c) {
        return c.isalnum() || c == '_' || c == '/' || c == '-';
    }

    // As core's is_valid_tag: a letter, then letters, digits, _ / -; not a hex colour.
    private static bool is_valid_tag(string tag) {
        if (tag.length == 0 || !tag[0].isalpha()) {
            return false;
        }
        bool hex = true;
        for (int i = 0; i < tag.length; i++) {
            if (!is_tag_char(tag[i])) {
                return false;
            }
            hex = hex && tag[i].isxdigit();
        }
        return !(hex && (tag.length == 3 || tag.length == 4 || tag.length == 6 || tag.length == 8));
    }

    // A line of one or more #tags and nothing else. Not one indented as code may be.
    private static bool is_tag_line(string line) {
        var indent = line.substring(0, line.length - line.chug().length);
        if (indent.length > 3 || indent.contains("\t")) {
            return false;
        }
        var tags = 0;
        foreach (var token in line.replace("\t", " ").replace("\r", " ").split(" ")) {
            if (token == "") {
                continue;
            }
            if (!token.has_prefix("#") || !is_valid_tag(token.substring(1))) {
                return false;
            }
            tags++;
        }
        return tags > 0;
    }

    // The cards in [keys] that another matches exactly, by the key given for each, such as
    // place and text: the same card twice, as far as anyone can tell.
    public static Gee.HashSet<string> duplicates(Gee.Map<string, string> keys) {
        var seen = new Gee.HashMap<string, string>();
        var found = new Gee.HashSet<string>();
        foreach (var entry in keys.entries) {
            if (seen.has_key(entry.value)) {
                found.add(seen[entry.value]);
                found.add(entry.key);
            } else {
                seen[entry.value] = entry.key;
            }
        }
        return found;
    }

    // The suggested tags to show: not on the card already, in the order suggested.
    public static Gee.ArrayList<string> tags_to_show(Gee.List<SuggestedTag> suggested,
                                                     string[] card_tags,
                                                     int limit = 8) {
        var shown = new Gee.ArrayList<string>();
        foreach (var suggestion in suggested) {
            if (shown.size >= limit) {
                break;
            }
            if (!(suggestion.tag in card_tags) && !shown.contains(suggestion.tag)) {
                shown.add(suggestion.tag);
            }
        }
        return shown;
    }

    private static string one_line(string text) {
        var lines = new StringBuilder();
        bool space = false;
        unichar c;
        int index = 0;
        while (text.get_next_char(ref index, out c)) {
            if (c.isspace()) {
                space = true;
                continue;
            }
            if (space) {
                lines.append_c(' ');
            }
            space = false;
            lines.append_unichar(c);
        }
        if (space) {
            lines.append_c(' ');
        }
        return lines.str;
    }

    private static string after_first_space(string text) {
        unichar c;
        int index = 0;
        while (text.get_next_char(ref index, out c)) {
            if (c.isspace()) {
                return text.substring(index);
            }
        }
        return text;
    }

    private static string before_last_space(string text) {
        int last = -1;
        unichar c;
        int index = 0;
        int start = 0;
        while (text.get_next_char(ref index, out c)) {
            if (c.isspace()) {
                last = start;
            }
            start = index;
        }
        return last >= 0 ? text.substring(0, last) : text;
    }
}

}
