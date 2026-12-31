namespace HolderLinux {

// The view only asks for work after a person confirms the daemon's preview.
// Polling, changing projects and opening Preferences never initiate a run.
internal class TagAssignmentsView : Gtk.Box {
    private ITagAssignmentApi? api;
    private TagPermission? current;
    private Gtk.Label progress = caption("");
    private Gtk.Button stop = new Gtk.Button.with_label("Stop");
    private Gtk.Button resume = new Gtk.Button.with_label("Resume…");
    private uint poll;
    private uint serial;
    private bool launching;
    private bool unavailable;
    private Gee.Map<string, string> note_titles = new Gee.HashMap<string, string>();
    public string? project_id;
    public signal void failed(string message);
    public signal void cloud_confirmed();
    public signal void saved(string project_id);
    public signal void changed();

    public TagAssignmentsView() {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 4, visible: false);
        append(progress);
        stop.clicked.connect(() => {
            if (current != null) end_permission.begin(current.assignment_id, false);
        });
        resume.clicked.connect(() => {
            if (current != null) confirm.begin((!) current);
        });
        append(NarrowLayout.wrapping_row({stop, resume}));
    }

    public void set_client(IHolderApi? client) {
        api = client as ITagAssignmentApi;
        launching = false;
        unavailable = false;
        display(null);
        refresh.begin();
    }

    public bool busy() {
        return launching || (current != null && current.active());
    }

    private static Gtk.Label caption(string text) {
        return new Gtk.Label(text) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }

    private static string description(TagPermission grant) {
        var deadline = new DateTime.from_unix_local(grant.expires_at);
        var provider = grant.runner_id == AiRunTarget.CHATGPT_PLAN ? "ChatGPT subscription"
            : grant.runner_id == "auto-local" ? "On this device" : grant.runner_id;
        return ("%s · %s · %s\n%s · %s\nAdd at most one existing tag per note from this list\n%s\n" +
                "Up to %d changes and %d model calls. Expires at %s.").printf(
            provider, grant.model, grant.account, grant.project_name, grant.project_id,
            string.joinv(", ", grant.tags), grant.max_changes, grant.max_calls, deadline.format("%X"));
    }

    private void display(TagPermission? grant) {
        serial++;
        if (poll != 0) {
            Source.remove(poll);
            poll = 0;
        }
        unavailable = false;
        var previous = current;
        current = grant;
        visible = grant != null;
        if (grant != null) {
            progress.label = "%s · %s · %d of %d checked · %d saved · %d calls".printf(
                grant.project_name, TagPermission.outcome(grant.status), grant.processed,
                grant.card_ids.length, grant.changed, grant.calls);
            if (!grant.active()) progress.label += "\nInspect changes and undo in History → Assistant assignments.";
            progress.tooltip_text = description(grant);
            stop.visible = grant.active();
            resume.visible = grant.status == "locked";
            if (grant.active()) schedule_refresh();
            if (grant.changed > 0 && (previous == null || previous.assignment_id != grant.assignment_id ||
                                      previous.changed != grant.changed)) saved(grant.project_id);
        }
        changed();
    }

    private void schedule_refresh() {
        if (poll != 0) return;
        poll = Timeout.add_seconds(1, () => {
            poll = 0;
            refresh.begin();
            return Source.REMOVE;
        });
    }

    public async void refresh() {
        var service = api;
        if (service == null) return;
        var request = ++serial;
        try {
            var grant = yield service.tag_permission();
            if (serial != request) return;
            // A model worker can still be waiting to start. Keep Stop available meanwhile.
            if (launching && current != null && (grant == null || current.assignment_id != grant.assignment_id ||
                                                 grant.status == "locked")) {
                schedule_refresh();
                return;
            }
            display(grant);
        } catch (Error e) {
            if (serial != request) return;
            unavailable = true;
            if (current != null && current.active()) {
                progress.label = "Progress unavailable. Check permission in Preferences → Privacy.";
                if (new DateTime.now_utc().to_unix() < current.expires_at) schedule_refresh();
            }
            changed();
        }
    }

    private async void end_permission(string id, bool revoke) {
        var service = api;
        if (service == null) return;
        try {
            var result = yield service.stop_tags(id, revoke);
            if (service == api && current != null && current.assignment_id == id) {
                launching = false;
                display(result);
            }
        } catch (Error e) {
            failed(e.message);
            refresh.begin();
        }
    }

    private static Adw.AlertDialog dialog(string heading, string body, Gtk.Box content, string action) {
        var popup = new Adw.AlertDialog(heading, body);
        popup.extra_child = new Gtk.ScrolledWindow() {
            hscrollbar_policy = Gtk.PolicyType.NEVER, child = content, propagate_natural_height = true,
            max_content_height = 300, min_content_height = 100
        };
        popup.add_response("cancel", "Cancel");
        popup.add_response("ok", action);
        popup.set_default_response("cancel");
        popup.set_close_response("cancel");
        return popup;
    }

    private static Gtk.CheckButton choice(string text) {
        var check = new Gtk.CheckButton();
        check.child = caption(text);
        return check;
    }

    private class Selection : Object {
        public Adw.AlertDialog picker;
        public Gee.ArrayList<Gtk.CheckButton> tags = new Gee.ArrayList<Gtk.CheckButton>();
        public Gee.ArrayList<Gtk.CheckButton> notes = new Gee.ArrayList<Gtk.CheckButton>();
        public Gee.ArrayList<string> names = new Gee.ArrayList<string>();
        private Gtk.SearchEntry search = new Gtk.SearchEntry() { placeholder_text = "Filter tags and notes" };

        public Selection(Gee.List<TagCount> available, Gee.List<CardSummary> cards) {
            var list = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            list.append(search);
            list.append(caption("Permitted tags"));
            foreach (var tag in available) append_choice(list, tags, tag.tag);
            list.append(caption("Saved notes"));
            var seen = new Gee.HashMap<string, int>();
            foreach (var card in cards) seen[card.title] = (seen.has_key(card.title) ? seen[card.title] : 0) + 1;
            // The ID only helps to tell notes with the same title apart.
            foreach (var card in cards) {
                names.add(seen[card.title] > 1 ? card.title + " · " + card.card_id : card.title);
                append_choice(list, notes, names[names.size - 1]);
            }
            picker = dialog("Delegate tags", "", list, "Review permission");
            search.search_changed.connect(update);
            update();
        }

        private void append_choice(Gtk.Box list, Gee.List<Gtk.CheckButton> choices, string text) {
            var check = choice(text);
            check.toggled.connect(update);
            choices.add(check);
            list.append(check);
        }

        private int filter(Gee.List<Gtk.CheckButton> choices, string query) {
            int selected = 0;
            foreach (var check in choices) {
                if (check.active) selected++;
                check.visible = check.active || query == "" || ((Gtk.Label) check.child).label.casefold().contains(query);
            }
            return selected;
        }

        private void update() {
            var query = search.text.strip().casefold();
            int allowed = filter(tags, query);
            int count = filter(notes, query);
            picker.body = ("%d of 8 tags · %d of 16 plain notes\n" +
                "Review the permission before anything is sent.").printf(allowed, count);
            picker.set_response_enabled("ok", count > 0 && count <= 16 && allowed > 0 && allowed <= 8);
        }
    }

    public async void select_notes(IHolderApi client, string project, string runner, string model) {
        var service = api;
        if (service == null || busy()) return;
        try {
            var cards = yield client.list_cards(project, "all");
            var tags = yield client.list_project_tags(project);
            if (api != service || project_id != project || busy()) return;
            if (cards.is_empty || tags.is_empty) {
                failed("This project needs a saved note and an existing tag.");
                return;
            }
            var selection = new Selection(tags, cards);
            if ((yield selection.picker.choose(this.get_parent(), null)) != "ok" ||
                project_id != project || service != api) return;
            string[] allowed = {};
            string[] ids = {};
            for (int i = 0; i < tags.size; i++) if (selection.tags[i].active) allowed += tags[i].tag;
            for (int i = 0; i < cards.size; i++) {
                if (!selection.notes[i].active) continue;
                ids += cards[i].card_id;
                note_titles[cards[i].card_id] = selection.names[i];
            }
            var grant = yield service.preview_tags(project, ids, allowed, runner, model);
            if (project_id != project || api != service || grant.project_id != project ||
                grant.runner_id != runner || busy()) return;
            yield confirm(grant);
        } catch (Error e) {
            failed(e.message);
        }
    }

    // A window opened after the assignment began only knows the IDs.
    private string note_name(string card_id) {
        return note_titles.has_key(card_id) ? note_titles[card_id] : card_id;
    }

    private async void confirm(TagPermission grant) {
        var service = api;
        var retry = grant.status == "locked";
        if (service == null || launching) return;
        var contents = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        contents.append(caption(description(grant)));
        var cloud = AiRunTarget.is_cloud(grant.runner_id);
        if (cloud) contents.append(caption("The selected cloud provider will receive each saved title and body " +
            "with the permitted tags, one note at a time. You can block cloud AI for this project in Config."));
        else contents.append(caption("Small on-device models make more mistakes. Check the new tags afterwards."));
        contents.append(caption("Changes save without further approval and may sync to other devices. " +
            "Stop in the Assistant or revoke in Preferences → Privacy. Review or undo in History."));
        foreach (var id in grant.card_ids) contents.append(caption(note_name(id)));
        var popup = dialog(retry ? "Resume tagging?" : "Allow this assignment once?",
            "Leave uncertain matches for review. Limits include all retries.", contents,
            retry ? "Resume" : "Allow once and start");
        if ((yield popup.choose(this.get_parent(), null)) != "ok" || service != api || launching) return;
        if (!retry && (project_id != grant.project_id || busy())) return;
        if (retry && (current == null || current.confirmation != grant.confirmation)) return;
        if (cloud) cloud_confirmed();
        launching = true;
        grant.status = "running";
        display(grant);
        try {
            var result = yield service.run_tags(grant);
            if (api != service || current == null || current.assignment_id != grant.assignment_id) return;
            launching = false;
            display(result);
        } catch (Error e) {
            if (service != api) return;
            launching = false;
            failed(e.message);
            yield refresh();
        }
    }

    public Adw.PreferencesGroup permissions() {
        refresh.begin();
        return new PermissionGroup(this);
    }

    private class PermissionGroup : Adw.PreferencesGroup {
        private TagAssignmentsView owner;
        private Adw.ActionRow row = new Adw.ActionRow() { use_markup = false };
        private Gtk.Button revoke = new Gtk.Button.with_label("Revoke") { valign = Gtk.Align.CENTER };
        private string id = "";

        public PermissionGroup(TagAssignmentsView owner) {
            title = "Assistant permissions";
            this.owner = owner;
            row.title = "One-time tag assignment";
            row.add_suffix(revoke);
            add(row);
            owner.changed.connect(update);
            revoke.clicked.connect(() => { owner.end_permission.begin(id, true); });
            update();
        }

        private void update() {
            var grant = owner.current;
            revoke.visible = grant != null && grant.active();
            id = grant == null ? "" : grant.assignment_id;
            // Not a nested ?:, as some versions of Vala 0.56 free its text too early.
            if (owner.unavailable) {
                row.subtitle = "Couldn’t check the current permission.";
            } else if (revoke.visible) {
                string[] names = {};
                foreach (var card_id in ((!) grant).card_ids) names += owner.note_name(card_id);
                row.subtitle = TagAssignmentsView.description((!) grant) + "\n" + string.joinv(", ", names);
            } else {
                row.subtitle = "No active permission. Start an assignment in the Assistant.";
            }
        }
    }
}
}
