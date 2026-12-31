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
}

// The person's projects that aren't on this device, why, and a way to bring back those that can be.
internal class MissingProjectsDialog : Adw.Dialog {
    private IHolderApi api;
    private IMissingProjectsApi missing_api;
    private uint retry_ms;
    private Gtk.Box content;
    private Gtk.Label status;
    private bool working = false;

    // A project was opened or fetched here. [show] is false while it has no cards to show, or when the
    // person has gone on to something else.
    public signal void project_arrived(string project_id, bool show);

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
            show_projects(yield missing_api.list_missing_projects());
        } catch (Error e) {
            say("Couldn't look for your projects: %s".printf(e.message));
        }
    }

    private void show_projects(Gee.ArrayList<MissingProject> missing) {
        for (var child = content.get_first_child(); child != null; child = content.get_first_child()) {
            content.remove((!) child);
        }
        if (missing.is_empty) {
            content.append(new Gtk.Label(MissingProjectsText.NONE) { wrap = true, xalign = 0.0f });
            return;
        }
        var list = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
        list.add_css_class("boxed-list");
        foreach (var project in missing) {
            list.append(row_for(project));
        }
        content.append(list);
    }

    private Gtk.Widget row_for(MissingProject project) {
        // Names and Git's errors are shown as they are, not as markup.
        var row = new Adw.ActionRow() { use_markup = false };
        row.set_title(MissingProjectsText.name(project));
        row.set_subtitle(MissingProjectsText.why(project));
        var action = MissingProjectsText.action(project);
        if (action != "") {
            var button = new Gtk.Button.with_label(action) { valign = Gtk.Align.CENTER };
            var project_id = project.project_id;
            var opens = project.reason != "not_fetched";
            button.clicked.connect(() => { bring_here.begin(project_id, opens); });
            row.add_suffix(button);
        }
        return row;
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
