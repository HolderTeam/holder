namespace HolderLinux {

// What Desktop says about projects that aren't on this device.
public class MissingProjectsText : Object {
    public const string NONE = "All your projects are on this device.";

    // The line under the project list; empty when there is nothing to say.
    public static string summary(Gee.Collection<MissingProject> missing) {
        var count = 0;
        foreach (var project in missing) {
            if (project.needs_attention) count++;
        }
        if (count == 0) return "";
        return count == 1 ? "1 project isn't here yet…" : "%d projects aren't here yet…".printf(count);
    }

    public static string name(MissingProject project) {
        return project.name != "" ? project.name : "A project whose name can't be read";
    }

    // Why it isn't here, and what to do about it.
    public static string why(MissingProject project) {
        const string UNREADABLE = "Holder can't read what Home says about it. It may be from a newer version of Holder.";
        switch (project.reason) {
        case "removed_here":
            if (project.can_be_opened) return "It was taken off this device.";
            return "It was taken off this device. " + (project.error != ""
                ? UNREADABLE
                : "It has never synced and its folder here is gone, so there's nothing to bring back.");
        case "never_synced":
            return "It has never synced, so its cards are only on the device it was made on. Open its Project " +
                "Settings there, choose Sync and keep it safe, and it will come here too.";
        case "not_fetched":
            return project.error != ""
                ? "Its cards couldn't be fetched: %s".printf(project.error)
                : "Its cards haven't been fetched yet.";
        default:
            return project.can_be_opened ? "Holder couldn't open it here yet." : UNREADABLE;
        }
    }

    // The button that brings it here; empty when nothing on this device can.
    public static string action(MissingProject project) {
        if (project.reason == "not_fetched") return "Sync Now";
        if (!project.can_be_opened) return "";
        return project.reason == "removed_here" ? "Bring Back" : "Try Again";
    }

    // The same two for one the person removed from their list.
    public static string why_removed(MissingProject project) {
        return project.can_be_opened ? "You removed it from your list." : why(project);
    }

    public static string action_for_removed(MissingProject project) {
        return project.can_be_opened ? "Bring Back" : "";
    }

    // One that is only waiting for its cards is on this device, and an unreadable one can't be changed.
    public static bool can_be_removed(MissingProject project) {
        return project.reason != "not_fetched" && project.name != "";
    }

    public static string remove_question(MissingProject project) {
        return "Remove “%s” from your projects?".printf(project.name);
    }

    public const string REMOVE_HELP =
        "None of your devices will list it any more. A device that has its cards keeps them, and a copy on a server " +
        "isn't deleted.\n\nYou can bring it back later, under Removed Projects.";
}

// The person's projects that aren't on this device, why, and a way to bring back those that can be.
internal class MissingProjectsDialog : Adw.Dialog {
    private IHolderApi api;
    private IMissingProjectsApi missing_api;
    private uint retry_ms;
    private Gtk.Box content;
    private Gtk.Label status;
    private bool working = false;
    private bool showing_removed = false;

    // A project was opened or fetched here. [show] is false while it has no cards to show, or when the
    // person has gone on to something else.
    public signal void project_arrived(string project_id, bool show);
    // One was removed from the person's list.
    public signal void list_changed();

    public MissingProjectsDialog(IHolderApi api, IMissingProjectsApi missing_api,
                                 uint retry_ms = SharedProjectSync.RETRY_MS) {
        Object(title: "Projects Not on This Device", content_width: 520,
               // It keeps the height it opens with, before the list has loaded.
               content_height: 360);
        this.api = api;
        this.missing_api = missing_api;
        this.retry_ms = retry_ms;

        content = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        status = new Gtk.Label("") { wrap = true, xalign = 0.0f, visible = false };
        var body = new Gtk.Box(Gtk.Orientation.VERTICAL, 12) {
            margin_top = 12, margin_bottom = 18, margin_start = 18, margin_end = 18
        };
        body.append(status);
        body.append(content);
        var scroll = new Gtk.ScrolledWindow() {
            hscrollbar_policy = Gtk.PolicyType.NEVER, vexpand = true
        };
        scroll.set_child(body);
        var view = new Adw.ToolbarView();
        view.add_top_bar(new Adw.HeaderBar());
        view.set_content(scroll);
        set_child(view);
    }

    public async void refresh() {
        try {
            var missing = yield missing_api.list_missing_projects();
            show_projects(missing, yield missing_api.list_missing_projects(true));
        } catch (Error e) {
            say("Couldn't look for your projects: %s".printf(e.message));
        }
    }

    private void show_projects(Gee.ArrayList<MissingProject> missing, Gee.ArrayList<MissingProject> removed) {
        for (var child = content.get_first_child(); child != null; child = content.get_first_child()) {
            content.remove((!) child);
        }
        if (missing.is_empty) {
            content.append(new Gtk.Label(MissingProjectsText.NONE) { wrap = true, xalign = 0.0f });
        } else {
            var list = boxed_list();
            foreach (var project in missing) {
                list.append(row_for(project, false));
            }
            content.append(list);
        }
        if (removed.is_empty) return;
        var those_removed = new Adw.ExpanderRow() { title = "Removed Projects", expanded = showing_removed };
        those_removed.notify["expanded"].connect(() => { showing_removed = those_removed.expanded; });
        foreach (var project in removed) {
            those_removed.add_row(row_for(project, true));
        }
        var removed_list = boxed_list();
        removed_list.append(those_removed);
        content.append(removed_list);
    }

    private static Gtk.ListBox boxed_list() {
        var list = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
        list.add_css_class("boxed-list");
        return list;
    }

    private Gtk.Widget row_for(MissingProject project, bool removed) {
        // Names and Git's errors are shown as they are, not as markup.
        var row = new Adw.ActionRow() { use_markup = false };
        row.set_title(MissingProjectsText.name(project));
        row.set_subtitle(removed ? MissingProjectsText.why_removed(project) : MissingProjectsText.why(project));
        var action = removed ? MissingProjectsText.action_for_removed(project) : MissingProjectsText.action(project);
        if (action != "") {
            var button = new Gtk.Button.with_label(action) { valign = Gtk.Align.CENTER };
            var project_id = project.project_id;
            var opens = project.reason != "not_fetched";
            button.clicked.connect(() => { bring_here.begin(project_id, opens); });
            row.add_suffix(button);
        }
        if (!removed && MissingProjectsText.can_be_removed(project)) {
            var remove = new Gtk.Button.from_icon_name("user-trash-symbolic") {
                valign = Gtk.Align.CENTER, tooltip_text = "Remove from your projects…"
            };
            remove.add_css_class("flat");
            remove.update_property(Gtk.AccessibleProperty.LABEL, "Remove %s from your projects".printf(project.name), -1);
            remove.clicked.connect(() => { ask_to_remove(project); });
            row.add_suffix(remove);
        }
        return row;
    }

    private void ask_to_remove(MissingProject project) {
        var question = new Adw.AlertDialog(
            MissingProjectsText.remove_question(project), MissingProjectsText.REMOVE_HELP);
        question.add_response("cancel", "Cancel");
        question.add_response("remove", "Remove");
        question.set_response_appearance("remove", Adw.ResponseAppearance.DESTRUCTIVE);
        question.set_default_response("cancel");
        question.set_close_response("cancel");
        question.response.connect((response) => {
            if (response == "remove") remove_from_list.begin(project.project_id);
        });
        question.present(this);
    }

    private async void remove_from_list(string project_id) {
        if (working) return;
        working = true;
        content.set_sensitive(false);
        var problem = "";
        try {
            yield missing_api.remove_missing_project(project_id);
            list_changed();
        } catch (Error e) {
            problem = "Couldn't remove it from your projects: %s".printf(e.message);
        }
        working = false;
        content.set_sensitive(true);
        say(problem);
        yield refresh();
    }

    private async void bring_here(string project_id, bool opens) {
        if (working) return;
        working = true;
        content.set_sensitive(false);
        say("Getting its cards…");
        try {
            if (opens) yield missing_api.open_missing_project(project_id);
            // One that came back from its folder is all here. The rest still need their cards.
            var waiting = (yield missing_api.list_missing_projects())
                .any_match((project) => project.project_id == project_id);
            var problem = waiting ? yield SharedProjectSync.run(api, project_id, false, retry_ms) : "";
            say(problem != "" ? "Its cards couldn't be fetched: %s".printf(problem) : "");
            project_arrived(project_id, problem == "" && get_mapped());
        } catch (Error e) {
            say("Couldn't bring it here: %s".printf(e.message));
        }
        working = false;
        content.set_sensitive(true);
        yield refresh();
    }

    private void say(string message) {
        status.set_text(message);
        status.set_visible(message != "");
    }
}

}
