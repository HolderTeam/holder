namespace HolderLinux {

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

    // Parse each operation independently, never execute anything in a reply.
    private AiPlanItem? parse_line(string line) throws Error {
        if (line.length > 65536 || line.contains("\\u0000") || !line.has_prefix("[")) return null;
        var parser = new Json.Parser();
        parser.load_from_data(line);
        var root = parser.get_root();
        if (root == null || root.get_node_type() != Json.NodeType.ARRAY) return null;
        var fields = root.get_array();
        if (fields.get_length() < 3 || fields.get_length() > 4) return null;
        foreach (var field in fields.get_elements()) {
            if (field.get_value_type() != typeof(string)) return null;
        }
        var kind = fields.get_string_element(0);
        var key = fields.get_string_element(1);
        var value = fields.get_string_element(2);
        if (key != "source" && !letter(key)) return null;
        if (kind == "edit" && key == "source" && fields.get_length() == 3
            && value.strip() != "" && value.length <= 32768 && value != source.before)
            return new AiPlanItem(kind, key, source.title, value);
        if (fields.get_length() != 4) return null;
        var last = fields.get_string_element(3);
        if (kind == "create" && letter(key)) {
            var card = new AiPlanItem(kind, key, value, last);
            return card.valid() ? card : null;
        }
        if (last.strip() == "" || last.length > 512 || value.length > 262 || value.strip() == "") return null;
        var item = new AiPlanItem(kind, key, value);
        item.reason = last;
        if (kind == "tag") {
            if (value.has_prefix("#")) item.title = value.substring(1);
            item.included = AiConnectionSuggestion.valid_tag(item.title);
        } else if (kind == "link" && value != key) {
            if (value.has_prefix("title:") && value.substring(6).strip() != "")
                item.existing = new AiConnectionSuggestion(true, value.substring(6).strip(), last);
            else if (value == "source" || letter(value)) item.destination = value;
            else return null;
        } else return null;
        return item;
    }

    public bool read_reply(string reply) {
        var additions = new Gee.ArrayList<AiPlanItem>();
        foreach (var raw in reply.split("\n")) {
            var line = raw.strip();
            if (line == "" || line == "```" || line == "```json") continue;
            // A model may separate the arrays as though they were in a list.
            if (line.has_suffix(",")) line = line.substring(0, line.length - 1).chomp();
            AiPlanItem? row = null;
            if (rows.size + additions.size + (replacement != null ? 1 : 0) < 16) {
                try {
                    row = parse_line(line);
                } catch (Error e) {
                    // Other independently readable lines can still be reviewed.
                }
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
        return !rows.is_empty;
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
