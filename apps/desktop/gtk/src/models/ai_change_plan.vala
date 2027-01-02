namespace HolderLinux {

// Hints for the existing permission picker. A model cannot supply a grant,
// change limits, or supply IDs. Only "source" refers to the saved source ID.
internal class AiPlanAssignment : Object {
    public AssignmentKind kind;
    public AiCardEdit source;
    public string target;
    public Gee.ArrayList<string> notes = new Gee.ArrayList<string>();
    public bool started { get; set; }

    public AiPlanAssignment(AssignmentKind kind, AiCardEdit source, string target) {
        this.kind = kind;
        this.source = source;
        this.target = target;
    }

    public string describe() {
        var to = target == "source" && kind != AssignmentKind.TAGS ? source.title : target;
        var task = kind == AssignmentKind.TAGS ? "Add #" + to
            : kind == AssignmentKind.LINKS ? "Link to “%s”".printf(to)
            : "Create summaries under “%s”".printf(to);
        string[] names = {};
        foreach (var note in notes) names += note == "source" ? source.title : note;
        return task + "\n" + string.joinv(", ", names);
    }

    // Never guess between two cards with the same title.
    public int match_note(Gee.List<CardSummary> cards, string name) {
        int found = -1;
        for (int i = 0; i < cards.size; i++) {
            var card = cards[i];
            if (card.project_id != source.project_id) continue;
            if (name == "source" ? card.card_id != source.card_id : card.title != name) continue;
            if (found >= 0) return -1;
            found = i;
        }
        return found;
    }
}

// Only the saved source and the plan's own new cards can be changed. A title
// can suggest another destination. The desktop must resolve it locally.
internal class AiPlanItem : AiDraftCard {
    public string kind;
    public string source;
    public string destination = "";
    public string reason = "";
    public AiConnectionSuggestion? existing;

    public AiPlanItem(string kind, string source, string title, string content = "") {
        base(title, content);
        this.kind = kind;
        this.source = source;
    }

    public string outcome() {
        switch (status) {
            case "created": return "Created";
            case "updated": return "Updated";
            case "added": return "Added";
            case "existing": return "Skipped · already present";
            case "stale": return "Needs fresh review";
            case "changed": return "Skipped · card changed";
            case "kept": return "Kept · later work depends on this card";
            case "undone": return "Undone";
            case "undo_pending": return "Undo not attempted";
            case "target_changed": return "Stopped · destination changed";
            case "missing": return "Stopped · card unavailable";
            case "locked": return "Project busy · retry";
            case "uncertain": return "Could not confirm · check card history";
            case "not_attempted": return "Not attempted";
            default: return "";
        }
    }

    public bool chosen() {
        return existing != null ? existing.selected() : included;
    }
}

internal class AiChangePlan : Object {
    public AiCardEdit source;
    public AiRunDetails? run_details;
    public Gee.ArrayList<AiPlanItem> rows = new Gee.ArrayList<AiPlanItem>();
    public Gee.ArrayList<string> questions = new Gee.ArrayList<string>();
    public Gee.ArrayList<AiPlanAssignment> assignments = new Gee.ArrayList<AiPlanAssignment>();
    public AiConnectionBatch destinations = new AiConnectionBatch();
    public AiPlanItem? replacement;
    public bool incomplete = false;
    private Gee.HashMap<string, AiPlanItem> drafts = new Gee.HashMap<string, AiPlanItem>();

    public AiChangePlan(AiCardEdit source) {
        this.source = source;
    }

    private static bool letter(string key) {
        return key.length == 1 && key[0] >= 'A' && key[0] <= 'H';
    }

    // Keep the reserved draft letters and explicit title references unambiguous.
    private string reference(string key) {
        if (key != "" && key == source.title && !letter(key) && !key.has_prefix("title:"))
            return "source";
        return key;
    }

    // Find the end of one flat array. Leave string decoding and field
    // validation to JSON-GLib, including when bodies contain e.g. "],[".
    private static int row_end(string text, int start) {
        bool quoted = false;
        int length = text.length;
        for (int i = start + 1; i < length && i - start < 65536; i++) {
            char c = text[i];
            if (quoted && c == '\\') i++;
            else if (c == '"') quoted = !quoted;
            else if (quoted && c == '\n') return -1;
            else if (!quoted && c == '[') return -1;
            else if (!quoted && c == ']') return i + 1;
        }
        return -1;
    }

    private static int skip_space(string text, int pos) {
        while (text[pos].isspace()) pos++;
        return pos;
    }

    // A reply can be JSON lines, comma-separated rows or lists of rows.
    // Recover at a newline after bad input, never by searching prose for JSON.
    private string? next_row(string text, ref int pos, ref int depth) {
        int length = text.length;
        while ((pos = skip_space(text, pos)) < length) {
            if (text[pos] == ']' && depth > 0) {
                depth--;
                pos = skip_space(text, pos + 1);
                if (text[pos] == ',') pos++;
                continue;
            }
            if (text[pos] == '[') {
                int next = skip_space(text, pos + 1);
                if (text[next] == '[') {
                    depth++;
                    pos = next;
                    continue;
                }
                int end = row_end(text, pos);
                if (end != -1) {
                    var row = text.substring(pos, end - pos);
                    pos = skip_space(text, end);
                    if (text[pos] == ',') pos++;
                    return row;
                }
            }
            int newline = text.index_of_char('\n', pos);
            if (newline == -1) newline = length;
            var line = text.substring(pos, newline - pos).chomp();
            if (line != "```" && line != "```json") incomplete = true;
            pos = newline;
        }
        if (depth != 0) incomplete = true;
        return null;
    }

    // Some models echo the split example from AiRunPostRoute. Check decoded
    // fields so JSON escapes cannot turn an example into a proposed change.
    private static bool has_plan_placeholder(string text) {
        return text.contains("{new title}") || text.contains("{details moved to the new card}")
            || text.contains("{complete revised text of the original card}")
            || text.contains("{why these cards belong together}") || text.contains("{what needs deciding}")
            || text.contains("{existing tag}") || text.contains("{note title}")
            || text.contains("{destination title}") || text.contains("{parent title}");
    }

    private static bool example_body(string text) {
        var body = text.strip();
        return body == "Markdown body" || body == "Complete replacement Markdown body";
    }

    // Parse each operation independently, never execute anything in a reply.
    private Json.Array? parse_line(string line) throws Error {
        if (line.length > 65536 || line.contains("\\u0000") || !line.has_prefix("[")) return null;
        var parser = new Json.Parser();
        parser.load_from_data(line);
        var root = parser.get_root();
        if (root == null || root.get_node_type() != Json.NodeType.ARRAY) return null;
        var fields = root.get_array();
        var count = fields.get_length();
        if (count < 2 || count > 19) return null;
        foreach (var field in fields.get_elements()) {
            if (field.get_value_type() != typeof(string) || has_plan_placeholder(field.get_string())) return null;
        }
        return fields;
    }

    private bool read_assignment(Json.Array fields) {
        if (fields.get_length() < 4) return false;
        AssignmentKind kind;
        switch (fields.get_string_element(1)) {
            case "tags": kind = AssignmentKind.TAGS; break;
            case "links": kind = AssignmentKind.LINKS; break;
            case "summaries":
                if (fields.get_length() > 11) return false;
                kind = AssignmentKind.SUMMARIES;
                break;
            default: return false;
        }
        var target = fields.get_string_element(2);
        if (kind == AssignmentKind.TAGS) {
            if (target.has_prefix("#")) target = target.substring(1);
            if (!AiConnectionSuggestion.valid_tag(target)) return false;
        }
        var task = new AiPlanAssignment(kind, source, target);
        for (uint i = kind == AssignmentKind.TAGS ? 3 : 2; i < fields.get_length(); i++) {
            var name = fields.get_string_element(i);
            if (letter(name) || name.strip() == "" || name.length > 512 || name.contains("\n") || name.contains("\r"))
                return false;
            if (i == 2) continue;
            if (task.notes.contains(name) || (kind != AssignmentKind.TAGS && target == name)) return false;
            task.notes.add(name);
        }
        assignments.add(task);
        return true;
    }

    private AiPlanItem? parse_change(Json.Array fields) {
        var count = fields.get_length();
        if (count < 3 || count > 5) return null;
        var kind = fields.get_string_element(0);
        var key = fields.get_string_element(1);
        var value = fields.get_string_element(2);
        // Some models append an explanation to every operation.
        if (kind == "create" && letter(key) && count >= 4) {
            var body = fields.get_string_element(3);
            if (example_body(body)) return null;
            var card = new AiPlanItem(kind, key, value, body);
            return card.valid() ? card : null;
        }
        if (count > 4) return null;
        var from = reference(key);
        if (from != "source" && !letter(from)) return null;
        if (kind == "edit" && from == "source" && value.strip() != ""
            && value.length <= 32768 && value != source.before && !example_body(value))
            return new AiPlanItem(kind, from, source.title, value);
        var reason = count == 4 ? fields.get_string_element(3).strip() : "";
        if (reason == "Reason") return null;
        var target = kind == "link" ? reference(value) : value;
        if (reason.length > 512 || target.length > 262 || target.strip() == "") return null;
        var item = new AiPlanItem(kind, from, target);
        item.reason = reason;
        if (kind == "tag") {
            if (value.has_prefix("#")) item.title = value.substring(1);
            item.included = AiConnectionSuggestion.valid_tag(item.title);
        } else if (kind == "link" && target != from) {
            if (target.has_prefix("title:") && target.substring(6).strip() != "")
                item.existing = new AiConnectionSuggestion(true, target.substring(6).strip(), reason);
            else if (target == "source" || letter(target)) item.destination = target;
            else return null;
        } else return null;
        return item;
    }

    public bool read_reply(string reply) {
        var additions = new Gee.ArrayList<AiPlanItem>();
        int pos = 0;
        int depth = 0;
        string? line;
        while ((line = next_row(reply, ref pos, ref depth)) != null) {
            AiPlanItem? row = null;
            if (rows.size + additions.size + questions.size + assignments.size + (replacement != null ? 1 : 0) >= 16) {
                incomplete = true;
                break;
            }
            try {
                var fields = parse_line(line);
                if (fields != null) {
                    var kind = fields.get_string_element(0);
                    if (kind == "question" && fields.get_length() == 2) {
                        var question = fields.get_string_element(1).strip();
                        if (question != "" && question.length <= 512) {
                            questions.add(question);
                            continue;
                        }
                    }
                    if (kind == "delegate" && read_assignment(fields)) continue;
                    row = parse_change(fields);
                }
            } catch (Error e) {
                // Other independently readable rows can still be reviewed.
            }
            if (row == null) {
                incomplete = true;
                continue;
            }
            if (row.kind == "create") {
                // Never guess which of two drafts a repeated letter meant.
                if (drafts.has_key(row.source)) return false;
                drafts[row.source] = row;
                rows.add(row);
            } else if (row.kind == "edit") {
                if (replacement != null) return false;
                replacement = row;
            } else additions.add(row);
        }
        if (replacement != null) rows.add(replacement);
        foreach (var row in additions) {
            if ((row.source != "source" && !drafts.has_key(row.source))
                || (row.destination != "" && row.destination != "source" && !drafts.has_key(row.destination))) {
                incomplete = true;
                continue;
            }
            if (row.existing != null) destinations.items.add(row.existing);
            rows.add(row);
        }
        // The edit may remove text intended for a draft we couldn't read.
        // Set this once so reopening the review respects the person's choice.
        if (replacement != null && (incomplete || !questions.is_empty || !assignments.is_empty))
            replacement.included = false;
        return !rows.is_empty || !questions.is_empty || !assignments.is_empty;
    }

    public string label(string key) {
        return key == "source" ? source.title : key + " · " + drafts[key].title;
    }

    public int selected_count() {
        int count = 0;
        foreach (var row in rows) if (row.chosen()) count++;
        return count;
    }

    public int saved = 0;
    public int reversed = 0;
    public bool locked = false;
    public bool stale = false;
    private Gee.ArrayList<AiPlanItem> approved = new Gee.ArrayList<AiPlanItem>();

    public void append_selection(Json.Builder builder) throws Error {
        var issue = problem();
        if (issue != "") throw new IOError.INVALID_ARGUMENT(issue);
        approved.clear();
        foreach (var row in rows) {
            row.status = "";
            if (!row.chosen()) continue;
            approved.add(row);
            var target = row.existing != null ? row.existing.target : null;
            var value = row.kind == "tag" ? row.title : row.kind == "link"
                ? (target == null ? row.destination : "existing") : row.content;
            builder.begin_object();
            builder.set_member_name("kind");
            builder.add_string_value(row.kind);
            builder.set_member_name("source");
            builder.add_string_value(row.source);
            builder.set_member_name("title");
            builder.add_string_value(row.kind == "create" ? row.title : "");
            builder.set_member_name("value");
            builder.add_string_value(value);
            builder.set_member_name("target_id");
            builder.add_string_value(target != null ? target.card_id : "");
            builder.set_member_name("target_revision");
            builder.add_string_value(target != null ? target.source_revision : "");
            if ((row.kind == "create" || row.kind == "edit") && row.edited(row.kind == "create"))
                builder.set_member_name("edited_by_user").add_boolean_value(true);
            builder.end_object();
        }
    }

    public bool edits_source() {
        return replacement != null && approved.contains(replacement);
    }

    public void receive(Json.Array results) throws Error {
        saved = reversed = 0;
        locked = stale = false;
        var ids = new Gee.HashMap<string, string>();
        ids["source"] = source.card_id;
        for (int i = 0; i < approved.size; i++) {
            var node = results.get_element(i);
            if (node.get_node_type() != Json.NodeType.OBJECT)
                throw new IOError.INVALID_DATA("Invalid plan result.");
            var data = node.get_object();
            var row = approved[i];
            row.status = data.get_string_member_with_default("status", "");
            row.card_id = data.get_string_member_with_default("card_id", "");
            if (row.outcome() == "") throw new IOError.INVALID_DATA("Unknown plan result.");
            if (row.status == "undone") reversed++;
            if (row.status == "locked") locked = true;
            if (row.status == "stale") stale = true;
            if (row.status == "created" || row.status == "updated" || row.status == "added") {
                var expected = row.kind == "create" ? "created" : row.kind == "edit" ? "updated" : "added";
                if (row.status != expected || row.card_id == "" ||
                    (row.kind == "create" ? ids.values.contains(row.card_id) : ids[row.source] != row.card_id))
                    throw new IOError.INVALID_DATA("Unexpected card in plan results.");
                ids[row.source] = row.card_id;
                saved++;
            }
        }
        if (stale && (locked || saved > 0)) throw new IOError.INVALID_DATA("Inconsistent plan results.");
    }

    public string problem() {
        foreach (var row in rows) {
            if (!row.chosen()) continue;
            if (row.kind == "create" && !row.valid()) return "Check the new card’s title and body.";
            if (row.kind == "edit" && (row.content.strip() == "" || row.content == source.before
                || row.content.length > 32768)) return "Change or exclude the proposed edit.";
            if (row.kind == "tag" && !AiConnectionSuggestion.valid_tag(row.title))
                return "Correct or uncheck invalid tags.";
            foreach (var key in new string[] {row.source, row.destination}) {
                if (key == "" || key == "source" || drafts[key].included) continue;
                var addition = row.kind == "link" ? "Link to " + (row.existing != null
                    ? row.existing.name : label(row.destination)) : "#" + row.title;
                return addition + " needs " + label(key) + ". Include the card or uncheck the addition.";
            }
        }
        return "";
    }
}

}
