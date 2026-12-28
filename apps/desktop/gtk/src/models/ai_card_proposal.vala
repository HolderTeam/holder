namespace HolderLinux {

// Drafts live in this window only. Neither a stored reply nor a streaming chunk
// carries a decision, an operation name or a card ID to write to.
internal class AiDraftCard : Object {
    public bool included { get; set; default = true; }
    public string title { get; set; }
    public string content { get; set; }
    public string status = "";
    public string card_id = "";

    public AiDraftCard(string title, string content) {
        this.title = title;
        this.content = content;
    }

    public bool valid() {
        if (title.strip() == "" || title.length > 512 || content.length > 32768) return false;
        for (int i = 0; i < title.length; i++) {
            var byte = (uint8) title[i];
            if (byte < 32 || byte == 127) return false;
        }
        return true;
    }
}

internal class AiCardProposal : Object {
    public string run_id;
    public string project_id;
    public string project_label;
    public string thread_id;
    public string assistant;
    public Gee.ArrayList<AiDraftCard> cards = new Gee.ArrayList<AiDraftCard>();
    public bool busy = false;
    public bool applied = false;
    public bool undone = false;
    public bool retry_pending = false;
    public string problem = "";
    private Json.Node? selection;
    public bool frozen { get { return selection != null; } }

    public AiCardProposal(string run_id, Project project, string thread_id, string assistant) {
        this.run_id = run_id;
        project_id = project.project_id;
        project_label = project.label;
        this.thread_id = thread_id;
        this.assistant = assistant;
    }

    // A level-two Markdown heading separates drafts. Keep code examples intact.
    public bool read_reply(string text) {
        string? title = null;
        string fence = "";
        var body = new StringBuilder();
        foreach (var line in text.split("\n")) {
            var trimmed = line.strip();
            if (fence == "" && line.has_prefix("## ") && trimmed != "##") {
                if (title != null) cards.add(new AiDraftCard((!) title, body.str.chomp()));
                if (cards.size >= 8) return false;
                title = line.substring(3).strip();
                body = new StringBuilder();
                continue;
            }
            if (fence != "" && trimmed.has_prefix(fence)) fence = "";
            else if (fence == "" && (trimmed.has_prefix("```") || trimmed.has_prefix("~~~")))
                fence = trimmed.substring(0, 3);
            if (title == null || (body.len == 0 && trimmed == "")) continue;
            body.append(line);
            body.append_c('\n');
        }
        if (title != null) cards.add(new AiDraftCard((!) title, body.str.chomp()));
        return !cards.is_empty;
    }

    public int selected_count() {
        int count = 0;
        foreach (var card in cards) {
            if (!card.included) continue;
            if (!card.valid()) return 0;
            count++;
        }
        return count;
    }

    // Freeze exactly what the person approved before the first request.
    // Even a lost HTTP response must leave a retry bound to the same selection.
    public string decision_body(bool undo) throws Error {
        if (selection == null) {
            if (undo || selected_count() == 0) throw new IOError.INVALID_ARGUMENT("Choose valid drafts first.");
            var selected = new Json.Builder();
            selected.begin_array();
            foreach (var card in cards) {
                if (!card.included) continue;
                selected.begin_object();
                selected.set_member_name("title");
                selected.add_string_value(card.title);
                selected.set_member_name("content");
                selected.add_string_value(card.content);
                selected.end_object();
            }
            selected.end_array();
            selection = selected.get_root();
        }
        var request = new Json.Builder();
        request.begin_object();
        request.set_member_name("project_id");
        request.add_string_value(project_id);
        request.set_member_name("thread_id");
        request.add_string_value(thread_id);
        request.set_member_name("action");
        request.add_string_value(undo ? "undo" : "create");
        request.set_member_name("cards");
        request.add_value(((!) selection).copy());
        request.end_object();
        return Json.to_string(request.get_root(), false);
    }

    public void receive(Json.Array results, bool undo) throws Error {
        if (selection == null || results.get_length() != ((!) selection).get_array().get_length())
            throw new IOError.INVALID_DATA("Unexpected number of card results.");
        foreach (var result in results.get_elements()) {
            if (result.get_node_type() != Json.NodeType.OBJECT)
                throw new IOError.INVALID_DATA("Invalid card result.");
            var row = result.get_object();
            var status = row.get_string_member_with_default("status", "");
            if (!(status in new string[]{"created", "changed", "missing", "undone", "uncertain", "not_created"})
                || (status == "created" && row.get_string_member_with_default("card_id", "") == ""))
                throw new IOError.INVALID_DATA("Unknown card result.");
        }
        uint index = 0;
        foreach (var card in cards) {
            if (!card.included) continue;
            var row = results.get_object_element(index++);
            card.card_id = row.get_string_member_with_default("card_id", "");
            card.status = row.get_string_member("status");
        }
        retry_pending = false;
        foreach (var card in cards) {
            if (!undo && card.status == "not_created") retry_pending = true;
        }
        applied = !retry_pending;
        undone = undo;
    }
}

}
