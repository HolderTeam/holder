namespace HolderLinux {

// A review replaces only the transcript area. Going back to the conversation
// leaves the editable selection intact until the person discards or applies it.
internal class AiCardReview : Gtk.Box {
    private AiCardProposal proposal;
    private Gtk.Button decide;
    private Gtk.Label feedback;
    internal signal void decision_requested(AiCardProposal proposal, bool undo);
    internal signal void dismissed(AiCardProposal proposal);
    internal signal void open_card(AiCardProposal source, string card_id);

    internal AiCardReview(AiCardProposal proposal) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 8);
        this.proposal = proposal;
        var title = new Gtk.Label("New cards in " + proposal.project_label) {
            xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
        title.add_css_class("heading");
        append(title);
        var source = new Gtk.Label("Proposed by " + proposal.assistant) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        source.add_css_class("dim-label");
        append(source);
        var rows = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        foreach (var draft in proposal.cards) {
            if (!proposal.applied && !proposal.retry_pending) rows.append(editor(draft));
            else if (draft.included) rows.append(result_row(draft));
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
