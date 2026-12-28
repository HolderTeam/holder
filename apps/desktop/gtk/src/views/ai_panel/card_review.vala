namespace HolderLinux {

// A review replaces only the transcript area. Going back to the conversation
// leaves the editable selection intact until the person discards or applies it.
internal class AiCardReview : Gtk.Box {
    private AiCardProposal proposal;
    private Gtk.Button decide;
    private Gtk.Label feedback;
    private Gtk.TextBuffer comparison;
    private Gtk.TextTag removed;
    private Gtk.TextTag added;
    internal signal void decision_requested(AiCardProposal proposal, bool undo);
    internal signal void dismissed(AiCardProposal proposal);
    internal signal void open_card(AiCardProposal source, string card_id);

    internal AiCardReview(AiCardProposal proposal) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 8);
        this.proposal = proposal;
        var heading = proposal.edit == null ? "New cards in " + proposal.project_label
            : "Edit in " + proposal.project_label + " · " + proposal.edit.title;
        var title = new Gtk.Label(heading) {
            xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
        title.add_css_class("heading");
        append(title);
        var source = new Gtk.Label("Proposed by " + proposal.assistant) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        source.add_css_class("dim-label");
        append(source);
        var rows = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        if (proposal.edit != null) {
            build_comparison(rows, proposal.edit, proposal.cards[0]);
        } else {
            foreach (var draft in proposal.cards) {
                if (!proposal.applied && !proposal.retry_pending) rows.append(editor(draft));
                else if (draft.included) rows.append(result_row(draft));
            }
        }
        var scroll = new Gtk.ScrolledWindow() {
            vexpand = true, hscrollbar_policy = Gtk.PolicyType.NEVER, min_content_height = 150
        };
        scroll.child = rows;
        append(scroll);
        feedback = new Gtk.Label("") { wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, xalign = 0 };
        append(feedback);
        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var discard = new Gtk.Button.with_label(proposal.frozen ? "Dismiss" : "Discard") {
            sensitive = !proposal.busy
        };
        discard.clicked.connect(() => dismissed(this.proposal));
        decide = new Gtk.Button();
        decide.clicked.connect(() => decision_requested(this.proposal, this.proposal.applied));
        if (!proposal.applied) decide.add_css_class("suggested-action");
        actions.append(decide);
        actions.append(discard);
        append(actions);
        update_action();
    }

    private void build_comparison(Gtk.Box rows, AiCardEdit edit, AiDraftCard draft) {
        var identity = new Gtk.Label("Card " + edit.card_id) {
            selectable = true, xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.CHAR
        };
        identity.add_css_class("dim-label");
        rows.append(identity);
        rows.append(new Gtk.Label(proposal.applied ? "Reviewed body" : "Proposed body") { xalign = 0 });
        var body = new Gtk.TextView() {
            editable = !proposal.frozen, wrap_mode = Gtk.WrapMode.WORD_CHAR,
            left_margin = 8, right_margin = 8, top_margin = 6, bottom_margin = 6
        };
        body.update_property(Gtk.AccessibleProperty.LABEL, "Proposed body", -1);
        var scroll = new Gtk.ScrolledWindow() {
            has_frame = true, min_content_height = 120, hscrollbar_policy = Gtk.PolicyType.NEVER
        };
        scroll.child = body;
        rows.append(scroll);
        draft.bind_property("content", body.buffer, "text", BindingFlags.BIDIRECTIONAL | BindingFlags.SYNC_CREATE);
        rows.append(new Gtk.Label("Changes from the saved text") { xalign = 0, wrap = true });
        var diff = new Gtk.TextView() {
            editable = false, wrap_mode = Gtk.WrapMode.WORD_CHAR, monospace = true, left_margin = 6, right_margin = 6
        };
        diff.update_property(Gtk.AccessibleProperty.LABEL, "Removed and added lines", -1);
        comparison = diff.buffer;
        removed = comparison.create_tag("removed", "background", "rgba(230,80,80,0.22)");
        added = comparison.create_tag("added", "background", "rgba(30,180,105,0.22)");
        rows.append(diff);
        draft.notify["content"].connect(update_comparison);
        draft.notify["content"].connect(update_action);
        update_comparison();
    }

    private void append_line(string prefix, string line, Gtk.TextTag? tag = null) {
        Gtk.TextIter end;
        comparison.get_end_iter(out end);
        var text = prefix + line + "\n";
        if (tag == null) comparison.insert(ref end, text, -1);
        else comparison.insert_with_tags(ref end, text, -1, tag);
    }

    private void update_comparison() {
        comparison.text = "";
        var original = ((!) proposal.edit).before.split("\n");
        var replacement = proposal.cards[0].content.split("\n");
        int line = 0;
        foreach (var change in EditorTextMerger.line_edits(original, replacement)) {
            while (line < change.from) append_line("  ", original[line++]);
            while (line < change.to) append_line("- ", original[line++], removed);
            for (int i = change.new_from; i < change.new_to; i++)
                append_line("+ ", replacement[i], added);
        }
        while (line < original.length) append_line("  ", original[line++]);
    }

    private Gtk.Box editor(AiDraftCard draft) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4) { sensitive = !proposal.frozen };
        var heading = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
        var include = new Gtk.CheckButton() { tooltip_text = "Include this card" };
        var title = new Gtk.Entry() { hexpand = true, placeholder_text = "Card title" };
        heading.append(include);
        heading.append(title);
        box.append(heading);
        var body = new Gtk.TextView() {
            wrap_mode = Gtk.WrapMode.WORD_CHAR, left_margin = 8, right_margin = 8,
            top_margin = 6, bottom_margin = 6
        };
        var scroll = new Gtk.ScrolledWindow() {
            has_frame = true, min_content_height = 104, hscrollbar_policy = Gtk.PolicyType.NEVER
        };
        scroll.child = body;
        box.append(scroll);
        // Property bindings keep the draft in sync without retaining an editor
        // (and its private text) after the person closes the review.
        var edit = BindingFlags.BIDIRECTIONAL | BindingFlags.SYNC_CREATE;
        draft.bind_property("included", include, "active", edit);
        draft.bind_property("title", title, "text", edit);
        draft.bind_property("content", body.buffer, "text", edit);
        include.bind_property("active", title, "sensitive", BindingFlags.SYNC_CREATE);
        include.bind_property("active", scroll, "sensitive", BindingFlags.SYNC_CREATE);
        draft.notify.connect(update_action);
        return box;
    }

    private Gtk.Widget result_row(AiDraftCard draft) {
        if (draft.status == "created" || draft.status == "changed") {
            var text = (draft.status == "created" ? "Open " : "Kept after changes · Open ") + draft.title;
            var button = new Gtk.Button.with_label(text);
            var label = button.child as Gtk.Label;
            if (label != null) {
                label.xalign = 0;
                label.wrap = true;
                label.wrap_mode = Pango.WrapMode.WORD_CHAR;
            }
            button.set_data<string>("card-id", draft.card_id);
            button.clicked.connect((source) => open_card(proposal, source.get_data<string>("card-id")));
            return button;
        }
        var detail = "Could not confirm. Check the project before trying again.";
        if (draft.status == "undone") detail = "Moved to Trash";
        if (draft.status == "missing") detail = "No longer in this project";
        if (draft.status == "not_created") detail = "Not created";
        var text = draft.title + " · " + detail;
        if (draft.status == "not_created" || draft.status == "uncertain") text += "\n" + draft.content;
        return new Gtk.Label(text) {
            xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
    }

    private void update_action() {
        int count = proposal.selected_count();
        if (proposal.edit != null) {
            decide.label = proposal.applied ? "Undo edit" : proposal.frozen ? "Retry edit" : "Apply edit";
            decide.sensitive = !proposal.busy && (proposal.applied || count > 0);
            decide.visible = !proposal.undone && proposal.cards[0].status != "uncertain"
                && proposal.cards[0].status != "missing";
            feedback.label = proposal.undone ? "Edit undone." : proposal.applied
                ? "Edit saved. Undo is available while the card is unchanged."
                : count == 0 ? "Make a change with a nonempty body up to 32 KiB."
                : "Only the body of this card will change.";
            if (proposal.problem != "") feedback.label = proposal.problem;
            return;
        }
        if (proposal.applied) {
            bool can_undo = false;
            foreach (var draft in proposal.cards) {
                if (draft.status == "created") can_undo = true;
            }
            decide.label = proposal.busy ? "Undoing…" : "Undo creation";
            decide.visible = can_undo && !proposal.undone;
            decide.sensitive = !proposal.busy;
            feedback.label = decide.visible ? "Undo moves unchanged cards to Trash." : "";
        } else {
            // Older valac frees a formatted label too early in nested ternaries.
            if (proposal.busy) decide.label = "Creating…";
            else if (proposal.frozen) decide.label = "Retry creation";
            else if (count == 1) decide.label = "Create 1 card";
            else decide.label = "Create %d cards".printf(count);
            decide.sensitive = count > 0 && !proposal.busy;
            feedback.label = count > 0 ? "Only checked drafts will be created."
                : "Select drafts with a title up to 512 bytes and a body up to 32 KiB.";
        }
        if (proposal.retry_pending)
            feedback.label = "Some cards could not be saved. If the project is busy, retry when it is free. Only unsaved cards with a known outcome will be retried.";
        if (proposal.problem != "") feedback.label = proposal.problem;
    }
}

}
