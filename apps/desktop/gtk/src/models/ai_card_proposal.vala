namespace HolderLinux {

// Drafts live in this window only. Neither a stored reply nor a streaming chunk
// carries a decision, an operation name or a card ID to write to.
internal class AiDraftCard : Object {
    public bool included { get; set; default = true; }
    public string title { get; set; }
    public string content { get; set; }
    public string status = "";
    public string card_id = "";

    private string proposed_title;
    private string proposed_body;

    public AiDraftCard(string title, string content) {
        proposed_title = title;
        proposed_body = content;
        this.title = title;
        this.content = content;
    }

    public bool edited(bool include_title) {
        return (include_title && title != proposed_title) || content != proposed_body;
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

// Copy the saved text before starting the run. The live editor can change
// while the assistant is working. Only a fresh review can change the base.
internal class AiCardEdit : Object {
    public string card_id { get; private set; }
    public string project_id { get; private set; }
    public string source_revision { get; private set; }
    public string base_revision { get; private set; }
    public string title { get; private set; }
    public string before { get; private set; }

    public bool suggest_connections { get; private set; }

    public bool suggest_plan { get; private set; }

    public AiCardEdit(CardDetail card, bool suggest_connections = false, bool suggest_plan = false) {
        this.suggest_plan = suggest_plan;
        this.suggest_connections = suggest_connections;
        card_id = card.card_id;
        project_id = card.project_id;
        source_revision = base_revision = card.revision;
        title = card.title;
        before = card.content;
    }

    public bool refresh(CardDetail card) {
        if (card.project_id != project_id || card.card_id != card_id || card.revision == "") return false;
        base_revision = card.revision;
        title = card.title;
        before = card.content;
        return true;
    }
}

internal class AiCardProposal : Object {
    public AiCardEdit? edit { get; private set; }
    public AiChangePlan? plan { get; private set; }
    public AiConnectionBatch? connections { get; private set; }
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

    public bool can_undo_partial_plan() {
        return frozen && !applied && plan != null && plan.locked && plan.saved > 0;
    }

    public AiCardProposal(string run_id, Project project, string thread_id, string assistant,
                          AiCardEdit? edit = null) {
        this.edit = edit;
        if (edit != null && edit.suggest_plan) plan = new AiChangePlan(edit);
        else if (edit != null && edit.suggest_connections) connections = new AiConnectionBatch();
        this.run_id = run_id;
        project_id = project.project_id;
        project_label = project.label;
        this.thread_id = thread_id;
        this.assistant = assistant;
    }

    // Some models present the entire replacement as a Markdown code sample.
    // Unwrap it once before review. Keep code cards and mixed replies intact.
    private static string proposed_body(string original, string reply) {
        const string start = "```markdown\n";
        const string end = "\n```";
        var text = reply.strip();
        if (!text.has_prefix(start) || !text.has_suffix(end) || text.length < start.length + end.length
            || original.strip().has_prefix("```markdown")) return reply;
        var body = text.substring(start.length, text.length - start.length - end.length);
        // A bare fence outside an example may close the first of several
        // samples. Only unwrap when all inner examples are unambiguous.
        string fence = "";
        foreach (var line in body.split("\n")) {
            var trimmed = line.strip();
            if (!trimmed.has_prefix("```") && !trimmed.has_prefix("~~~")) continue;
            int width = 3;
            while (width < trimmed.length && trimmed[width] == trimmed[0]) width++;
            if (fence != "") {
                if (trimmed.has_prefix(fence) && width == trimmed.length) fence = "";
            } else {
                if (width == trimmed.length) return reply;
                fence = trimmed.substring(0, width);
            }
        }
        return fence == "" ? body : reply;
    }

    // A level-two Markdown heading separates drafts. Keep code examples intact.
    public bool read_reply(string text) {
        if (plan != null) return plan.read_reply(text);
        if (connections != null) return connections.read_reply(text);
        if (edit != null) {
            var replacement = proposed_body(edit.before, text);
            if (replacement.strip() == "") return false;
            var draft = new AiDraftCard(edit.title, replacement);
            draft.card_id = edit.card_id;
            cards.add(draft);
            return true;
        }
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
        if (plan != null) return plan.selected_count();
        if (connections != null) return connections.selected_count();
        if (edit != null) {
            var card = cards[0];
            return card.status != "missing" && card.status != "uncertain"
                && card.content.strip() != "" && card.content.length <= 32768
                && edit.before.length <= 32768 && card.content != edit.before ? 1 : 0;
        }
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
            if (connections != null && connections.invalid_selection())
                throw new IOError.INVALID_ARGUMENT("Correct or uncheck invalid tags.");
            if (undo || selected_count() == 0) throw new IOError.INVALID_ARGUMENT("Choose valid drafts first.");
            var selected = new Json.Builder();
            selected.begin_array();
            if (plan != null) plan.append_selection(selected);
            if (connections != null) connections.append_selection(selected);
            foreach (var card in cards) {
                if (!card.included) continue;
                selected.begin_object();
                selected.set_member_name("title");
                selected.add_string_value(card.title);
                selected.set_member_name("content");
                selected.add_string_value(card.content);
                if (card.edited(edit == null)) selected.set_member_name("edited_by_user").add_boolean_value(true);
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
        request.add_string_value(undo ? "undo" : edit != null ? "apply" : "create");
        if (edit == null) {
            request.set_member_name("cards");
            request.add_value(((!) selection).copy());
        } else {
            request.set_member_name("card_id");
            request.add_string_value(edit.card_id);
            request.set_member_name("source_revision");
            request.add_string_value(edit.source_revision);
            if (plan != null) {
                request.set_member_name("before");
                request.add_string_value(plan.edits_source() ? edit.before : "");
                request.set_member_name("changes");
                request.add_value(((!) selection).copy());
                request.end_object();
                return Json.to_string(request.get_root(), false);
            }
            request.set_member_name("base_revision");
            request.add_string_value(edit.base_revision);
            if (connections != null) {
                request.set_member_name("additions");
                request.add_value(((!) selection).copy());
            } else {
                request.set_member_name("before");
                request.add_string_value(edit.before);
                request.set_member_name("after");
                var replacement = ((!) selection).get_array().get_object_element(0);
                request.add_string_value(replacement.get_string_member("content"));
                if (replacement.has_member("edited_by_user"))
                    request.set_member_name("edited_by_user").add_boolean_value(true);
            }
        }
        request.end_object();
        return Json.to_string(request.get_root(), false);
    }

    // A stale POST never wrote anything. Preserve the person's proposed
    // replacement, show the new base and wait for an explicit second click.
    public void refresh_comparison(CardDetail latest) throws Error {
        if (connections != null && connections.stale && edit != null && edit.refresh(latest)) {
            foreach (var item in connections.items) {
                if (item.status == "stale") item.status = "";
                else if (item.status != "") item.included = false;
            }
            selection = null;
            connections.stale = false;
            problem = "The source changed. Inspect its latest text and confirm the selection again.";
            return;
        }
        if (edit == null || cards[0].status != "stale" || !edit.refresh(latest))
            throw new IOError.INVALID_DATA("The original card is unavailable.");
        cards[0].title = edit.title;
        cards[0].status = "";
        selection = null;
        problem = "The card changed. Review the latest text and your proposal again before applying.";
    }

    private void receive_edit(Json.Object row, bool undo) throws Error {
        var status = row.get_string_member_with_default("status", "");
        if (row.get_string_member_with_default("card_id", "") != cards[0].card_id
            || !(status in new string[]{"updated", "stale", "locked", "missing", "changed", "undone", "uncertain"}))
            throw new IOError.INVALID_DATA("Unexpected edit result.");
        cards[0].status = status;
        switch (status) {
            case "updated": applied = true; break;
            case "stale": problem = "The card changed. Reload the comparison before applying."; break;
            case "locked": problem = "The project is busy. Retry when it is free."; break;
            case "missing": problem = "This card is unavailable. Your proposed text is still here."; break;
            case "uncertain": problem = "Could not confirm the edit. Check the card and its history."; break;
            case "changed": problem = "Kept a later change. The edit was not undone."; break;
            case "undone": applied = true; break;
        }
        undone = status == "undone" || status == "changed" || (undo && status == "missing");
    }

    public void receive(Json.Array results, bool undo) throws Error {
        if (selection == null || results.get_length() != ((!) selection).get_array().get_length())
            throw new IOError.INVALID_DATA("Unexpected number of card results.");
        if (plan != null) {
            plan.receive(results);
            if (plan.stale) {
                selection = null;
                problem = "A card changed. Nothing was saved. Exclude outdated links or request a fresh plan.";
            }
            applied = undo || (!plan.locked && !plan.stale);
            undone = undo && !plan.locked;
            return;
        }
        if (connections != null) {
            connections.receive(results, edit.card_id);
            applied = undo || (!connections.stale && !connections.locked);
            undone = undo && !connections.locked;
            return;
        }
        if (edit != null) {
            if (results.get_element(0).get_node_type() != Json.NodeType.OBJECT)
                throw new IOError.INVALID_DATA("Invalid edit result.");
            receive_edit(results.get_object_element(0), undo);
            return;
        }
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
