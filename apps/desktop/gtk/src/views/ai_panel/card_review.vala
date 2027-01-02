namespace HolderLinux {

// A review replaces only the transcript area. Going back to the conversation
// leaves the editable selection intact until the person discards or applies it.
internal class AiCardReview : Gtk.Box {
    private AiCardProposal proposal;
    private Gtk.Button decide;
    private Gtk.Label feedback;
    private Gtk.TextBuffer comparison;
    private Gee.ArrayList<Gtk.Expander> plan_sections = new Gee.ArrayList<Gtk.Expander>();
    internal Gtk.Box tasks = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
    private Gtk.TextTag removed;
    private Gtk.TextTag added;
    internal signal void decision_requested(AiCardProposal proposal, bool undo);
    internal signal void dismissed(AiCardProposal proposal);
    internal signal void open_card(AiCardProposal source, string card_id);
    internal signal void review_assignment(AiCardProposal source, AiPlanAssignment task);

    internal AiCardReview(AiCardProposal proposal) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 8);
        this.proposal = proposal;
        var heading = proposal.edit == null ? "New cards in " + proposal.project_label
            : "Edit in " + proposal.project_label + " · " + proposal.edit.title;
        if (proposal.plan != null) heading = "Plan changes in " + proposal.project_label;
        if (proposal.connections != null) heading = "Tags and links in " + proposal.project_label;
        var title = new Gtk.Label(heading) {
            xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
        title.add_css_class("heading");
        append(title);
        var source = new Gtk.Label("Proposed by " + proposal.assistant) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        source.add_css_class("dim-label");
        append(source);
        var rows = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        if (proposal.plan != null) {
            build_plan(rows, proposal.plan);
        } else if (proposal.connections != null) {
            build_connections(rows, (!) proposal.edit, proposal.connections);
        } else if (proposal.edit != null) {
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
        if (proposal.can_undo_partial_plan()) {
            var undo = new Gtk.Button.with_label("Undo plan") { sensitive = !proposal.busy };
            undo.clicked.connect(() => decision_requested(this.proposal, true));
            actions.append(undo);
        }
        actions.append(discard);
        append(actions);
        update_action();
    }

    private static Gtk.Label wrapped(string text) {
        return new Gtk.Label(text) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }

    private Gtk.Expander inspect(AiCardEdit card, string caption) {
        var details = new Gtk.Expander(caption);
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        var id = wrapped("Card " + card.card_id);
        id.selectable = true;
        id.add_css_class("dim-label");
        box.append(id);
        var text = wrapped(card.before);
        text.selectable = true;
        box.append(text);
        details.child = box;
        return details;
    }

    private void build_plan(Gtk.Box rows, AiChangePlan plan) {
        rows.append(inspect(plan.source, "Source · " + plan.source.title + " · " + plan.source.card_id));
        if (!plan.questions.is_empty) {
            var heading = wrapped("Questions for you");
            heading.add_css_class("heading");
            rows.append(heading);
            foreach (var question in plan.questions) {
                var label = wrapped("• " + question);
                label.selectable = true;
                rows.append(label);
            }
        }
        if (!plan.assignments.is_empty && !proposal.undone) {
            var heading = wrapped("Optional assignments");
            heading.add_css_class("heading");
            rows.append(heading);
            rows.append(wrapped("Choose the notes and review the limits with the selected assistant. " +
                "Each assignment starts separately and can be undone in History."));
            foreach (var task in plan.assignments) add_assignment(task);
            rows.append(tasks);
        }
        if (!plan.rows.is_empty && (!plan.assignments.is_empty || !plan.questions.is_empty)) {
            var heading = wrapped("Changes to review");
            heading.add_css_class("heading");
            rows.append(heading);
            if (plan.replacement != null && !proposal.frozen)
                rows.append(wrapped("Check the edit to the original card before including it."));
        }
        if (plan.incomplete || plan.destinations.incomplete) {
            var warning = "Some suggestions could not be read. ";
            if (plan.incomplete && plan.replacement != null && !proposal.frozen)
                warning += "Check for missing text before including the edit to the original card.";
            else warning += "Check the conversation for missing changes.";
            rows.append(wrapped(warning));
        }
        var binding = BindingFlags.BIDIRECTIONAL | BindingFlags.SYNC_CREATE;
        foreach (var item in plan.rows) {
            var line = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
            var include = new Gtk.CheckButton() { valign = Gtk.Align.START, sensitive = !proposal.frozen };
            var section = new Gtk.Expander(null) { hexpand = true };
            section.label_widget = wrapped("");
            plan_sections.add(section);
            var details = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
            section.child = details;
            line.append(include);
            line.append(section);
            rows.append(line);
            item.notify.connect(update_action);
            var target = item.existing;
            if (target == null) {
                item.bind_property("included", include, "active", binding);
            } else {
                include.sensitive = !proposal.frozen && target.target != null;
                target.bind_property("included", include, "active", binding);
                target.notify.connect(update_action);
                if (target.choices.is_empty) details.append(wrapped("No matching card in this project."));
                if (!proposal.frozen && (target.choices.size > 1 || target.target == null)) {
                    section.expanded = true;
                    Gtk.CheckButton? group = null;
                    foreach (var choice in target.choices) {
                        var pick = destination(target, choice, include);
                        if (group == null) group = pick;
                        else pick.group = group;
                        details.append(pick);
                        details.append(inspect(choice, "Inspect destination"));
                    }
                } else if (target.target != null)
                    details.append(inspect(target.target, "Inspect destination · " + target.target.card_id));
            }
            if (item.kind == "create") {
                details.append(editor(item, false));
            } else if (item.kind == "edit") {
                build_comparison(details, plan.source, item);
                section.expanded = true;
            } else if (item.kind == "tag") {
                var name = new Gtk.Entry() { max_length = 256, editable = !proposal.frozen };
                name.update_property(Gtk.AccessibleProperty.LABEL, "Tag name", -1);
                item.bind_property("title", name, "text", binding);
                details.append(name);
                if (!item.included) section.expanded = true;
            }
            if (item.reason != "") details.append(wrapped(item.reason));
            if (item.kind == "create" && item.status == "created") details.append(result_row(item));
        }
    }

    private void add_assignment(AiPlanAssignment task) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        box.append(wrapped(task.describe()));
        var action = new Gtk.Button.with_label("Review assignment…") { halign = Gtk.Align.START };
        action.clicked.connect(() => {
            if (!task.started && !proposal.busy) review_assignment(proposal, task);
        });
        task.bind_property("started", action, "sensitive", BindingFlags.INVERT_BOOLEAN | BindingFlags.SYNC_CREATE);
        task.bind_property("started", action, "label", BindingFlags.SYNC_CREATE,
            (binding, val, ref target) => {
                target.set_string(val.get_boolean() ? "Permission confirmed" : "Review assignment…");
                return true;
            });
        box.append(action);
        tasks.append(box);
    }

    private void update_plan(AiChangePlan plan, int count) {
        for (int i = 0; i < plan.rows.size; i++) {
            var item = plan.rows[i];
            var name = plan.label(item.source);
            string title;
            if (item.kind == "create") title = "Create " + name;
            else if (item.kind == "edit") title = "Edit " + name;
            else if (item.kind == "tag") title = "Tag " + name + " · #" + item.title;
            else {
                var target = item.existing;
                var to = target == null ? plan.label(item.destination) : target.name;
                if (target != null) to += target.target != null ? " · " + target.target.card_id
                    : target.choices.is_empty ? " · unavailable" : " · choose destination";
                title = "Link " + name + " → " + to;
            }
            if (proposal.frozen && item.chosen() && item.status != "")
                title += " · " + item.outcome();
            var section = plan_sections[i];
            section.get_parent().visible = !proposal.frozen || item.chosen();
            ((Gtk.Label) section.label_widget).label = title;
            section.update_property(Gtk.AccessibleProperty.LABEL, title, -1);
            section.get_prev_sibling().update_property(Gtk.AccessibleProperty.LABEL, "Include " + title, -1);
        }
        var issue = plan.problem();
        decide.visible = !plan.rows.is_empty && !proposal.undone && (!proposal.applied || plan.saved > 0 || plan.locked);
        if (proposal.applied) decide.label = plan.locked ? "Retry undo" : "Undo plan";
        else decide.label = proposal.frozen ? "Retry plan" : "Apply selected (%d)".printf(count);
        decide.sensitive = !proposal.busy && count > 0 && issue == "";
        if (proposal.problem != "") feedback.label = proposal.problem;
        else if (proposal.can_undo_partial_plan())
            feedback.label = "%d saved before the project became busy. Retry or undo the saved changes.".printf(plan.saved);
        else if (plan.locked) feedback.label = "The project is busy. Retry when it is free.";
        else if (proposal.undone) feedback.label = "%d changes undone. Check each result above.".printf(plan.reversed);
        else if (proposal.applied) feedback.label = plan.saved == 0 ? "Check each result above."
            : "%d changes saved. Undo moves unchanged new cards to Trash.".printf(plan.saved);
        else if (plan.rows.is_empty) feedback.label = "There are no card changes to apply.";
        else feedback.label = issue != "" ? issue : "Only checked changes will be saved.";
    }

    private void build_connections(Gtk.Box rows, AiCardEdit source, AiConnectionBatch batch) {
        var heading = wrapped("From " + source.title);
        heading.add_css_class("heading");
        rows.append(heading);
        rows.append(inspect(source, "Inspect source"));
        if (batch.incomplete) rows.append(wrapped("Some suggestions could not be read. Check the conversation for missing changes."));
        foreach (var item in batch.items) {
            if (proposal.frozen && !item.selected()) continue;
            var section = new Gtk.Box(Gtk.Orientation.VERTICAL, 5);
            section.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
            string title = "#" + item.name;
            if (item.link) title = source.title + " → " + item.name;
            var check = new Gtk.CheckButton() { child = wrapped(title) };
            check.sensitive = !proposal.frozen && item.status == "" && (!item.link || item.target != null);
            item.bind_property("included", check, "active", BindingFlags.BIDIRECTIONAL | BindingFlags.SYNC_CREATE);
            item.notify["included"].connect(update_action);
            item.notify["target"].connect(update_action);
            if (!item.link && !proposal.frozen && item.status == "") {
                check.child = wrapped("#");
                check.update_property(Gtk.AccessibleProperty.LABEL, "Include tag", -1);
                var input = new Gtk.Entry() { hexpand = true, max_length = 256 };
                input.update_property(Gtk.AccessibleProperty.LABEL, "Tag name", -1);
                item.bind_property("name", input, "text", BindingFlags.BIDIRECTIONAL | BindingFlags.SYNC_CREATE);
                item.notify["name"].connect(update_action);
                var row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
                row.append(check);
                row.append(input);
                section.append(row);
                var hint = wrapped("Start with a letter. Use letters, numbers, /, _ or -. Avoid colour codes.");
                hint.add_css_class("error");
                hint.visible = !AiConnectionSuggestion.valid_tag(input.text);
                input.changed.connect((entry) => {
                    hint.visible = !AiConnectionSuggestion.valid_tag(entry.text);
                });
                section.append(hint);
            } else section.append(check);
            section.append(wrapped(item.reason));
            if (item.status != "") {
                var note = wrapped(item.outcome());
                note.add_css_class("heading");
                section.append(note);
            }
            if (item.link && item.status == "" && !proposal.frozen &&
                (item.choices.size > 1 || (item.target == null && !item.choices.is_empty))) {
                section.append(wrapped("Choose the destination before including this link."));
                Gtk.CheckButton? group = null;
                foreach (var choice in item.choices) {
                    var pick = destination(item, choice, check);
                    if (group == null) group = pick;
                    else pick.group = group;
                    section.append(pick);
                    section.append(inspect(choice, "Inspect destination"));
                }
            } else if (item.target != null) {
                section.append(wrapped("To " + item.target.title + " · " + item.target.card_id));
                section.append(inspect(item.target, "Inspect destination"));
            }
            rows.append(section);
        }
    }

    private static Gtk.CheckButton destination(AiConnectionSuggestion item, AiCardEdit card,
                                                Gtk.CheckButton include) {
        var choice = new Gtk.CheckButton() {
            child = wrapped(card.title + " · " + card.card_id), active = item.target == card
        };
        choice.toggled.connect((button) => {
            if (!button.active) return;
            item.target = card;
            include.sensitive = true;
            item.included = true;
        });
        return choice;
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
        var replacement = (proposal.plan != null ? proposal.plan.replacement.content : proposal.cards[0].content).split("\n");
        int line = 0;
        foreach (var change in EditorTextMerger.line_edits(original, replacement)) {
            while (line < change.from) append_line("  ", original[line++]);
            while (line < change.to) append_line("- ", original[line++], removed);
            for (int i = change.new_from; i < change.new_to; i++)
                append_line("+ ", replacement[i], added);
        }
        while (line < original.length) append_line("  ", original[line++]);
    }

    private Gtk.Box editor(AiDraftCard draft, bool with_check = true) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4) { sensitive = !proposal.frozen };
        var heading = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
        var include = new Gtk.CheckButton() { tooltip_text = "Include this card" };
        var title = new Gtk.Entry() { hexpand = true, placeholder_text = "Card title" };
        include.visible = with_check;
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
        if (proposal.plan != null) {
            update_plan(proposal.plan, count);
            return;
        }
        if (proposal.connections != null) {
            var batch = proposal.connections;
            if (proposal.applied) decide.label = "Undo additions";
            else if (proposal.frozen) decide.label = "Retry additions";
            else decide.label = "Apply selected (%d)".printf(count);
            decide.visible = !proposal.undone && (!proposal.applied || batch.added > 0 || batch.locked);
            bool invalid = !proposal.frozen && batch.invalid_selection();
            decide.sensitive = !proposal.busy && count > 0 && !invalid;
            if (invalid) feedback.label = "Correct or uncheck invalid tags.";
            else if (batch.locked) feedback.label = "The project is busy. Retry when it is free.";
            else if (proposal.undone) feedback.label = "Undo complete. Check each result above.";
            else if (proposal.applied) feedback.label = "%d added. Check each result above.".printf(batch.added);
            else feedback.label = "Only checked additions will be saved.";
            if (proposal.problem != "") feedback.label = proposal.problem;
            return;
        }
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
