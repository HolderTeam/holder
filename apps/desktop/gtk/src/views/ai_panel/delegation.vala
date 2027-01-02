namespace HolderLinux {

// The view only asks for work after a person confirms the daemon's preview.
// Polling, changing projects and opening Preferences never initiate a run.
internal class DelegationView : Gtk.Box {
    private IDelegationApi? api;
    private AssignmentPermission? current;
    private Gtk.Label progress = caption("");
    private Gtk.Button stop = new Gtk.Button.with_label("Stop");
    private Gtk.Button resume = new Gtk.Button.with_label("Resume…");
    private Gtk.Button inspect = new Gtk.Button.with_label("Inspect changes");
    private Gtk.Label other_project = caption("");
    private uint poll;
    private uint serial;
    private bool launching;
    private bool choosing;
    private bool unavailable;
    // A suggestion whose start failed, and its permission, until the daemon says whether it has it.
    private AiPlanAssignment? unsettled;
    private string unsettled_id = "";
    private Gee.Map<string, string> note_titles = new Gee.HashMap<string, string>();
    public string? project_id { get; set; }
    public signal void inspect_requested(string project_id, string assignment_id);
    public signal void failed(string message);
    public signal void cloud_confirmed();
    public signal void saved(string project_id);
    public signal void changed();

    public DelegationView() {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 4, visible: false);
        // Long destination titles must leave room for Stop in the pinned footer.
        progress.ellipsize = Pango.EllipsizeMode.END;
        progress.lines = 4;
        append(progress);
        stop.clicked.connect(() => {
            if (current != null) end_permission.begin(current.assignment_id, false);
        });
        resume.clicked.connect(() => {
            if (current != null) confirm.begin((!) current);
        });
        inspect.tooltip_text = "Review this assignment and its undo options in project History";
        inspect.clicked.connect(() => {
            var grant = current;
            if (grant != null && !grant.active() && grant.project_id == project_id)
                inspect_requested(grant.project_id, grant.assignment_id);
        });
        append(NarrowLayout.wrapping_row({stop, resume, inspect}));
        append(other_project);
        notify["project-id"].connect(update_inspection);
    }

    private void update_inspection() {
        var grant = current;
        bool finished = grant != null && !grant.active();
        inspect.visible = finished && grant.project_id == project_id;
        other_project.visible = finished && !inspect.visible;
        if (other_project.visible)
            other_project.label = "Open “%s” to inspect this assignment.".printf(grant.project_name);
    }

    public void set_client(IHolderApi? client) {
        api = client as IDelegationApi;
        launching = false;
        unavailable = false;
        display(null);
        refresh.begin();
    }

    public bool busy() {
        return launching || (current != null && current.active());
    }

    public string? active_id_here() {
        if (current == null || !current.active() || current.project_id != project_id) return null;
        return current.assignment_id;
    }

    private static Gtk.Label caption(string text) {
        return new Gtk.Label(text) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }

    private static string description(AssignmentPermission grant) {
        var deadline = new DateTime.from_unix_local(grant.expires_at);
        var provider = grant.runner_id == AiRunTarget.CHATGPT_PLAN ? "ChatGPT subscription"
            : grant.runner_id == AiRunTarget.AUTO_LOCAL ? "On this device" : grant.runner_id;
        string task = "Add at most one existing tag per note from this list\n" + string.joinv(", ", grant.tags);
        if (grant.links())
            task = "Add a reference from each matching source to this destination only\n“%s” · %s".printf(
                grant.target_title, grant.target_id);
        if (grant.summaries())
            task = "Create at most one short summary card per source under this parent only\n“%s” · %s".printf(
                grant.target_title, grant.target_id);
        string limit = grant.max_changes == 1 ? "1 change" : "%d changes".printf(grant.max_changes);
        if (grant.summaries())
            limit = grant.max_changes == 1 ? "1 new card" : "%d new cards".printf(grant.max_changes);
        string calls = grant.max_calls == 1 ? "1 model call" : "%d model calls".printf(grant.max_calls);
        return ("%s · %s · %s\n%s · %s\n%s\nUp to %s and %s. Expires at %s.").printf(
            provider, grant.model, grant.account, grant.project_name, grant.project_id,
            task, limit, calls, deadline.format("%X"));
    }

    private void display(AssignmentPermission? grant) {
        serial++;
        if (poll != 0) {
            Source.remove(poll);
            poll = 0;
        }
        unavailable = false;
        var previous = current;
        current = grant;
        update_inspection();
        visible = grant != null;
        if (grant != null) {
            string calls = grant.calls == 1 ? "1 call" : "%d calls".printf(grant.calls);
            progress.label = "%s · %s · %d of %d checked · %d saved · %s".printf(
                grant.project_name, AssignmentPermission.outcome(grant.status, grant.kind), grant.processed,
                grant.card_ids.length, grant.changed, calls);
            if (grant.active()) progress.label += "\n" + grant.model;
            if (grant.links()) progress.label += "\nLinks to “" + grant.target_title + "”";
            if (grant.summaries()) progress.label += "\nSummaries under “" + grant.target_title + "”";
            if (grant.status == "locked" && grant.kind == AssignmentKind.TAGS)
                progress.label += "\nAdding tags";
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
            var grant = yield service.assignment_permission();
            if (serial != request) return;
            // A model worker can still be waiting to start. Keep Stop available meanwhile.
            if (launching && current != null && (grant == null || current.assignment_id != grant.assignment_id ||
                                                 grant.status == "locked")) {
                schedule_refresh();
                return;
            }
            display(grant);
            if (unsettled != null) {
                // It never began, so the plan can offer it again.
                if (grant == null || grant.assignment_id != unsettled_id) ((!) unsettled).started = false;
                unsettled = null;
            }
        } catch (Error e) {
            if (serial != request) return;
            unavailable = true;
            if (current != null && current.active()) {
                progress.label = "Progress unavailable. Check permission in Preferences → Assistant.";
                if (new DateTime.now_utc().to_unix() < current.expires_at) schedule_refresh();
            }
            changed();
        }
    }

    private async void end_permission(string id, bool revoke) {
        var service = api;
        if (service == null) return;
        try {
            if (current == null || current.assignment_id != id) return;
            var result = yield service.stop_assignment((!) current, revoke);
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

        public Gtk.DropDown? destination;
        private bool summaries;
        private string warning = "";

        public Selection(Gee.List<TagCount> available, Gee.List<CardSummary> cards, AssignmentKind kind) {
            summaries = kind == AssignmentKind.SUMMARIES;
            var list = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            var seen = new Gee.HashMap<string, int>();
            foreach (var card in cards) seen[card.title] = (seen.has_key(card.title) ? seen[card.title] : 0) + 1;
            // The ID only helps to tell notes with the same title apart.
            foreach (var card in cards) {
                names.add(seen[card.title] > 1 ? card.title + " · " + card.card_id : card.title);
            }
            if (kind != AssignmentKind.TAGS) {
                list.append(caption(summaries ? "Create summaries under" : "Link matching notes to"));
                var options = new Gtk.StringList({ summaries ? "Choose a parent…" : "Choose a destination…" });
                foreach (var name in names) options.append(name);
                var title = new Gtk.PropertyExpression(typeof(Gtk.StringObject), null, "string");
                destination = new Gtk.DropDown(options, title) {
                    enable_search = true,
                    search_match_mode = Gtk.StringFilterMatchMode.SUBSTRING
                };
                list.append(destination);
                search.placeholder_text = "Filter source notes";
                list.append(search);
                list.append(caption("Source notes"));
            } else {
                list.append(search);
                list.append(caption("Permitted tags"));
                foreach (var tag in available) append_choice(list, tags, tag.tag);
                list.append(caption("Saved notes"));
            }
            foreach (var name in names) append_choice(list, notes, name);
            string heading = kind == AssignmentKind.LINKS ? "Delegate links" : "Delegate tags";
            if (summaries) heading = "Create summary cards";
            picker = dialog(heading, "", list, "Review permission");
            if (destination != null) destination.notify["selected"].connect(update);
            search.search_changed.connect(update);
            update();
        }

        public void suggest(AiPlanAssignment task, Gee.List<TagCount> available, Gee.List<CardSummary> cards) {
            bool missing = false;
            int target = -1;
            if (destination != null) {
                target = task.match_note(cards, task.target);
                if (target < 0) missing = true;
                else destination.selected = target + 1;
            } else {
                bool found = false;
                for (int i = 0; i < available.size; i++) {
                    if (available[i].tag != task.target) continue;
                    tags[i].active = true;
                    found = true;
                    break;
                }
                missing = !found;
            }
            foreach (var name in task.notes) {
                int index = task.match_note(cards, name);
                if (index < 0 || index == target) missing = true;
                else notes[index].active = true;
            }
            if (missing) warning = "Some suggestions were missing or ambiguous. Check the selection.\n";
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
            if (destination != null) {
                uint target = destination.selected;
                for (int i = 0; i < notes.size; i++) {
                    notes[i].sensitive = i + 1 != target;
                    if (i + 1 == target) notes[i].active = false;
                }
                int selected = filter(notes, query);
                int limit = summaries ? 8 : 16;
                string task = summaries ? "Choose one parent." : "Choose one destination.";
                picker.body = warning + ("%d of %d source notes\n%s Review the permission before anything is sent.").printf(
                    selected, limit, task);
                picker.set_response_enabled("ok", selected > 0 && selected <= limit && target > 0 && target <= notes.size);
                return;
            }
            int allowed = filter(tags, query);
            int count = filter(notes, query);
            picker.body = warning + ("%d of 8 tags · %d of 16 plain notes\n" +
                "Review the permission before anything is sent.").printf(allowed, count);
            picker.set_response_enabled("ok", count > 0 && count <= 16 && allowed > 0 && allowed <= 8);
        }
    }

    public async void select_notes(IHolderApi client, string project, string runner, string model,
                                   AssignmentKind kind = AssignmentKind.TAGS, AiPlanAssignment? suggestion = null) {
        bool with_destination = kind != AssignmentKind.TAGS;
        var service = api;
        // Two quick clicks can arrive while the first local list is still loading.
        if (service == null || busy() || choosing || project_id != project) return;
        if (suggestion != null && (suggestion.started || suggestion.kind != kind ||
            suggestion.source.project_id != project)) return;
        choosing = true;
        try {
            var cards = yield client.list_cards(project, "all");
            Gee.List<TagCount> tags = new Gee.ArrayList<TagCount>();
            if (!with_destination) tags = yield client.list_project_tags(project);
            if (api != service || project_id != project || busy()) return;
            if (with_destination ? cards.size < 2 : (cards.is_empty || tags.is_empty)) {
                failed(with_destination ? "Choose a project with at least two saved notes."
                             : "This project needs a saved note and an existing tag.");
                return;
            }
            var selection = new Selection(tags, cards, kind);
            if (suggestion != null) selection.suggest(suggestion, tags, cards);
            if ((yield selection.picker.choose(this.get_parent(), null)) != "ok" ||
                project_id != project || service != api || busy() || (suggestion != null && suggestion.started)) return;
            string[] allowed = {};
            string[] ids = {};
            for (int i = 0; i < tags.size; i++) if (selection.tags[i].active) allowed += tags[i].tag;
            for (int i = 0; i < cards.size; i++) {
                if (!selection.notes[i].active) continue;
                ids += cards[i].card_id;
                note_titles[cards[i].card_id] = selection.names[i];
            }
            AssignmentPermission grant;
            if (with_destination) {
                uint index = ((!) selection.destination).selected;
                if (index == 0 || index > cards.size) return;
                string target_id = cards[(int) index - 1].card_id;
                if (kind == AssignmentKind.SUMMARIES)
                    grant = yield service.preview_summaries(project, ids, target_id, runner, model);
                else
                    grant = yield service.preview_links(project, ids, target_id, runner, model);
                if (grant.target_id != target_id) return;
            } else {
                grant = yield service.preview_tags(project, ids, allowed, runner, model);
            }
            if (project_id != project || api != service || grant.project_id != project ||
                grant.runner_id != runner || grant.kind != kind || busy()) return;
            yield confirm(grant, suggestion);
        } catch (Error e) {
            failed(e.message);
        } finally {
            choosing = false;
        }
    }

    private string[] source_names(AssignmentPermission grant) {
        string[] names = {};
        for (int i = 0; i < grant.card_ids.length; i++) {
            string id = grant.card_ids[i];
            string name = id;
            if (grant.kind != AssignmentKind.TAGS)
                name = "“%s” · %s".printf(grant.source_titles[i], id);
            else if (note_titles.has_key(id)) name = note_titles[id];
            names += id in grant.too_long_card_ids ? "Too long · " + name : name;
        }
        return names;
    }

    private const string NOTE_LIMIT = "The limit is about 4,000 characters including the title, " +
        "or fewer in some languages.";

    private async void confirm(AssignmentPermission grant, AiPlanAssignment? suggestion = null) {
        var service = api;
        var retry = grant.status == "locked";
        if (service == null || launching) return;
        var contents = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        int skipped = grant.too_long_card_ids.length;
        if (grant.max_calls == 0) {
            var notice = new Adw.AlertDialog("All selected notes are too long",
                "Choose shorter notes. " + NOTE_LIMIT + " Nothing has been sent to the assistant.");
            notice.add_response("close", "Close");
            notice.set_close_response("close");
            yield notice.choose(this.get_parent(), null);
            return;
        }
        contents.append(caption(description(grant)));
        var cloud = AiRunTarget.is_cloud(grant.runner_id);
        if (cloud) {
            string extra = grant.links() ? " with the destination title" : " with the permitted tags";
            if (grant.summaries()) extra = "";
            string sources = skipped > 0 ? "each eligible source title and body" : "each saved source title and body";
            contents.append(caption("The selected cloud provider will receive " + sources +
                extra + ", one note at a time. You can turn off online services for this project in its settings."));
        } else contents.append(caption("Small on-device models make more mistakes. Check the changes afterwards."));
        contents.append(caption("Changes save without further approval and may sync to other devices. " +
            "Stop in the Assistant or revoke in Preferences → Assistant. Review or undo in History."));
        if (grant.summaries())
            contents.append(caption("Holder names each card “Summary of” followed by the source title. " +
                "It skips titles already in use under this parent. Check summaries for mistakes."));
        if (grant.kind != AssignmentKind.TAGS) contents.append(caption("Source notes"));
        foreach (var name in source_names(grant)) contents.append(caption(name));
        string details = grant.summaries() ? "Existing cards stay unchanged. Limits include all retries."
                                           : "Leave uncertain matches for review. Limits include all retries.";
        if (skipped > 0) {
            string warning = skipped == 1 ? "One note is too long and will be skipped."
                : "%d notes are too long and will be skipped.".printf(skipped);
            details = warning + " " + NOTE_LIMIT + "\n\n" + details;
        }
        var popup = dialog(retry ? "Resume this assignment?" : "Allow this assignment once?", details, contents,
            retry ? "Resume" : "Allow once and start");
        if ((yield popup.choose(this.get_parent(), null)) != "ok" || service != api || launching) return;
        if (!retry && (project_id != grant.project_id || busy())) return;
        if (retry && (current == null || current.confirmation != grant.confirmation)) return;
        if (suggestion != null) {
            if (suggestion.started) return;
            suggestion.started = true;
        }
        if (cloud) cloud_confirmed();
        launching = true;
        grant.status = "running";
        display(grant);
        try {
            var result = yield service.run_assignment(grant);
            if (api != service || current == null || current.assignment_id != grant.assignment_id) return;
            launching = false;
            display(result);
        } catch (Error e) {
            if (service != api) return;
            launching = false;
            unsettled = suggestion;
            unsettled_id = grant.assignment_id;
            failed(e.message);
            yield refresh();
        }
    }

    public Adw.PreferencesGroup permissions() {
        return new PermissionGroup(this);
    }

    private class PermissionGroup : Adw.PreferencesGroup {
        private DelegationView owner;
        private Adw.ActionRow row = new Adw.ActionRow() { use_markup = false };
        private Gtk.Button revoke = new Gtk.Button.with_label("Revoke") { valign = Gtk.Align.CENTER };
        private string id = "";

        public PermissionGroup(DelegationView owner) {
            title = "What It May Do";
            this.owner = owner;
            row.title = "One-time assignment";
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
                var names = owner.source_names((!) grant);
                row.subtitle = DelegationView.description((!) grant) + "\n" + string.joinv(", ", names);
            } else {
                row.subtitle = "No active permission. Start an assignment in the Assistant.";
            }
        }
    }
}
}
