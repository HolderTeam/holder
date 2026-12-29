namespace HolderLinux {

// A name in a model reply is a hint for the local picker, never an API target.
internal class AiConnectionSuggestion : Object {
    public bool link;
    public string name;
    public string reason;
    public bool included { get; set; default = true; }
    public Gee.ArrayList<AiCardEdit> choices = new Gee.ArrayList<AiCardEdit>();
    public AiCardEdit? target { get; set; }
    public string status = "";
    public bool changed_now = false;

    public AiConnectionSuggestion(bool link, string name, string reason) {
        this.link = link;
        this.name = name;
        this.reason = reason;
    }

    public bool selected() {
        return included && (!link || target != null);
    }

    public string outcome() {
        switch (status) {
            case "added": return "Added";
            case "undone": return "Undone";
            case "existing": return "Skipped · already present";
            case "duplicate": return "Skipped · repeated suggestion";
            case "invalid": return "Skipped · invalid addition";
            case "missing": return "Skipped · card unavailable";
            case "changed": return "Kept a later change";
            case "target_changed": return "Skipped · destination changed";
            case "locked": return "Project busy · retry";
            case "uncertain": return "Could not confirm · check the card";
            case "stale": return "Source changed";
            default: return "";
        }
    }
}

internal class AiConnectionBatch : Object {
    public Gee.ArrayList<AiConnectionSuggestion> items = new Gee.ArrayList<AiConnectionSuggestion>();
    public bool stale = false;
    public bool locked = false;
    public int added = 0;
    public bool incomplete = false;

    public bool read_reply(string text) {
        foreach (var line in text.split("\n")) {
            var fields = line.split("|", 3);
            if (fields.length != 3) continue;
            var kind = fields[0].strip().up();
            if (kind.has_prefix("- ") || kind.has_prefix("* ")) kind = kind.substring(2).strip();
            if (kind != "TAG" && kind != "LINK") continue;
            var name = fields[1].strip();
            var reason = fields[2].strip();
            if (kind == "TAG" && name.has_prefix("#")) name = name.substring(1);
            if (name == "" || name.length > 256 || reason == "" || reason.length > 512 || items.size >= 8) {
                incomplete = true;
                continue;
            }
            items.add(new AiConnectionSuggestion(kind == "LINK", name, reason));
        }
        return !items.is_empty;
    }

    public int selected_count() {
        int count = 0;
        foreach (var item in items) if (item.selected()) count++;
        return count;
    }

    public void append_selection(Json.Builder selected) {
        foreach (var item in items) {
            if (!item.selected()) continue;
            selected.begin_object();
            selected.set_member_name("kind");
            selected.add_string_value(item.link ? "link" : "tag");
            selected.set_member_name("value");
            selected.add_string_value(item.link ? item.target.card_id : item.name);
            selected.set_member_name("target_revision");
            selected.add_string_value(item.link ? item.target.source_revision : "");
            selected.end_object();
        }
    }

    public void receive(Json.Array results, string source_id) throws Error {
        uint index = 0;
        stale = locked = false;
        added = 0;
        foreach (var item in items) {
            if (!item.selected()) continue;
            var node = results.get_element(index++);
            if (node.get_node_type() != Json.NodeType.OBJECT)
                throw new IOError.INVALID_DATA("Invalid connection result.");
            var row = node.get_object();
            var previous = item.status;
            item.status = row.get_string_member_with_default("status", "");
            item.changed_now = item.status != previous && (item.status == "added" || item.status == "undone");
            if (row.get_string_member_with_default("card_id", "") != source_id || item.outcome() == "")
                throw new IOError.INVALID_DATA("Unexpected connection result.");
            if (item.status == "added") added++;
            if (item.status == "locked") locked = true;
            if (item.status == "stale") stale = true;
        }
    }
}

}
