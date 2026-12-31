namespace HolderLinux {

// Project Settings → Sync: the server that has a copy of the project, and how syncing goes.
public class SyncSettings : Object {
    private const uint REFRESH_SECONDS = 30;

    private IHolderApi api;
    private Project project;
    private GitSyncController controller;
    private ServerAccess access;
    private IUriLauncher launcher;
    private ITextClipboard clipboard;
    private bool working = false;
    private uint refreshing = 0;
    private uint generation = 0;
    private Adw.ActionRow? state_row;
    private string drawn = "";
    private Gee.ArrayList<Adw.PreferencesGroup> groups = new Gee.ArrayList<Adw.PreferencesGroup>();
    private Adw.PreferencesGroup github_group = new Adw.PreferencesGroup();

    internal GitHubAccessSection github_access;
    internal Adw.AlertDialog? confirming;
    internal ChangeServerDialog? changing;
    public Adw.PreferencesPage page { get; private set; }

    public signal void keep_safe_requested();
    public signal void said(string message);
    // Its server, or how syncing went.
    public signal void changed();
    public signal void pulled();
    public signal void card_open_requested(string card_id);
    public signal void compare_requested(string original_id, string copy_id);
    public signal void activity_requested(string kind, string message, ActivityDetails? details);
    public signal void help_requested();

    public SyncSettings(IHolderApi api, Project project, ServerAccess access, GitSyncController? controller = null,
                        IUriLauncher? launcher = null, ITextClipboard? clipboard = null) {
        this.api = api;
        this.project = project;
        this.access = access;
        this.controller = controller ?? new GitSyncController();
        this.controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
            activity_requested(kind, message, details);
        });
        this.launcher = launcher ?? new AppInfoUriLauncher();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        github_access = new GitHubAccessSection(this.launcher);
        github_access.set_api_client(api);
        github_access.toast_requested.connect((message) => { said(message); });
        github_access.sync_requested.connect(() => { sync_now.begin(); });
        github_group.add(github_access.widget);
        github_access.widget.bind_property("visible", github_group, "visible", BindingFlags.SYNC_CREATE);
        page = new Adw.PreferencesPage() {
            name = "sync", title = "Sync", icon_name = "view-refresh-symbolic"
        };
        page.map.connect(shown);
        page.unmap.connect(hidden);
        render();
    }

    public string summary() {
        return SyncText.summary(project);
    }

    private void shown() {
        refresh.begin();
        refreshing = Timeout.add_seconds(REFRESH_SECONDS, () => {
            refresh.begin();
            return Source.CONTINUE;
        });
    }

    private void hidden() {
        if (refreshing != 0) Source.remove(refreshing);
        refreshing = 0;
    }

    public async void refresh() {
        var current = ++generation;
        try {
            foreach (var listed in yield api.list_projects()) {
                if (current != generation) return;
                if (listed.project_id == project.project_id) project = listed;
            }
        } catch (Error e) {
            return; // what is shown was true a moment ago, and it's asked again
        }
        var before = drawn;
        render();
        if (drawn != before) changed();
        if (page.get_mapped()) github_access.check.begin();
    }

    // What is shown

    // Drawn anew only when something is different, so that a button being used isn't taken away.
    private void render() {
        var now = to_draw();
        if (now == drawn) {
            if (state_row != null) ((!) state_row).subtitle = state_text();
            return;
        }
        drawn = now;
        state_row = null;
        foreach (var group in groups) page.remove(group);
        groups.clear();
        github_access.set_project(project);
        if (project.is_only_here) render_only_here();
        else render_synced();
        var read = new Gtk.Button.with_label("Read");
        read.clicked.connect(() => { help_requested(); });
        add_group(new Adw.PreferencesGroup()).add(
            row("How syncing works", "What is safe, other devices, and what to do when it stops", read));
    }

    private string to_draw() {
        var all = new StringBuilder("%s\n%s\n%s\n%s".printf(
            project.label, project.git_remote_url ?? "", SyncText.problem(project), working.to_string()));
        foreach (var copy in project.sync.conflict_copies) {
            all.append("\n%s\t%s\t%s\t%s".printf(
                copy.copy_id, copy.copy_title, copy.original_title ?? "", copy.original_trashed.to_string()));
        }
        return all.str;
    }

    private string state_text() {
        var state = working ? "Syncing…" : SyncText.state(project, new DateTime.now_utc().to_unix());
        return "%s · %s".printf(SyncText.repository(((!) project.git_remote_url).strip()), state);
    }

    private Adw.PreferencesGroup add_group(Adw.PreferencesGroup group) {
        groups.add(group);
        page.add(group);
        return group;
    }

    private static Adw.ActionRow row(string title, string subtitle, Gtk.Widget? button = null) {
        var row = new Adw.ActionRow() { use_markup = false, title = title, subtitle = subtitle };
        if (button != null) {
            ((!) button).valign = Gtk.Align.CENTER;
            row.add_suffix((!) button);
        }
        return row;
    }

    private void render_only_here() {
        var keep = new Gtk.Button.with_label("Keep It Safe…") { halign = Gtk.Align.CENTER };
        keep.add_css_class("suggested-action");
        keep.add_css_class("pill");
        keep.clicked.connect(() => { keep_safe_requested(); });
        var status = new Adw.StatusPage() {
            icon_name = "computer-symbolic", title = "Only on This Device",
            description = "If you lose this computer, you lose these cards.", child = keep
        };
        status.add_css_class("compact");
        add_group(new Adw.PreferencesGroup()).add(status);
        var own = new Gtk.Button.with_label("Connect…");
        own.clicked.connect(change_server);
        add_group(new Adw.PreferencesGroup() { title = "Advanced" }).add(
            row("Use a repository you have", "One you made yourself, or that already has this project", own));
    }

    private void render_synced() {
        var address = ((!) project.git_remote_url).strip();
        var web = GitSyncPresenter.web_url_from_remote(address);
        var problem = SyncText.problem(project);
        var here = add_group(new Adw.PreferencesGroup() {
            description = SyncText.what_is_safe(project.privacy_mode == "encrypted_git")
        });
        var sync = new Gtk.Button.with_label("Sync Now") { sensitive = !working };
        sync.clicked.connect(() => { sync_now.begin(); });
        state_row = row(SyncText.server(address), state_text(), sync);
        here.add((!) state_row);
        if (problem != "" && !working) {
            var trouble = row("Needs attention", problem);
            var icon = new Gtk.Image.from_icon_name("dialog-warning-symbolic");
            icon.add_css_class("warning");
            trouble.add_prefix(icon);
            here.add(trouble);
        }
        if (web != "") {
            var open = new Gtk.Button.with_label("Open");
            open.clicked.connect(() => { open_page(web); });
            here.add(row("Open its page", "See the repository in your browser", open));
        }
        var copy = new Gtk.Button.with_label("Copy");
        copy.clicked.connect(copy_address);
        here.add(row("Address", address, copy));

        page.add(github_group);
        groups.add(github_group);
        render_conflicts();

        var change = add_group(new Adw.PreferencesGroup() { title = "Change This" });
        var another = new Gtk.Button.with_label("Change…") { sensitive = !working };
        another.clicked.connect(change_server);
        change.add(row("Use another server", "Move it to another repository", another));
        var stop = new Gtk.Button.with_label("Stop…") { sensitive = !working };
        stop.add_css_class("destructive-action");
        stop.clicked.connect(confirm_stopping);
        change.add(row("Stop syncing", "The copy that is already there stays", stop));
    }

    private void render_conflicts() {
        if (project.sync.conflict_copies.is_empty) return;
        var group = add_group(new Adw.PreferencesGroup() {
            title = "Two Versions of a Card",
            description = "Changed on two devices at once. Both versions are kept."
        });
        foreach (var kept in project.sync.conflict_copies) {
            var copy = kept;
            if (copy.original_title != null && !copy.original_trashed) {
                var compare = new Gtk.Button.with_label("Compare…");
                compare.clicked.connect(() => { compare_requested(copy.original_id, copy.copy_id); });
                group.add(row((!) copy.original_title, "The other version is “%s”".printf(copy.copy_title), compare));
            } else {
                var open = new Gtk.Button.with_label("Open");
                open.clicked.connect(() => { card_open_requested(copy.copy_id); });
                group.add(row(copy.copy_title, copy.original_trashed ? "The original is in Trash"
                                                                     : "The original isn't here any more", open));
            }
        }
    }

    // What it does

    internal async void sync_now() {
        if (working || project.is_only_here) return;
        working = true;
        render();
        try {
            var outcome = yield controller.sync_now_flow(api, project.project_id);
            if (outcome.error_title != "") said(outcome.error_title);
            else if (outcome.toast_message != "") said(outcome.toast_message);
            if (outcome.pull_succeeded) pulled();
        } catch (Error e) {
            said("Couldn't sync. %s".printf(e.message));
        }
        working = false;
        render();
        yield refresh();
    }

    private void open_page(string url) {
        try {
            launcher.launch(url);
        } catch (Error e) {
            said("Couldn't open the browser. Go to %s.".printf(url));
        }
    }

    private void copy_address() {
        said(clipboard.set_text(((!) project.git_remote_url).strip()) ? "Copied the address." : "Couldn't copy the address.");
    }

    internal void change_server() {
        var dialog = new ChangeServerDialog(api, project, controller, access, launcher, clipboard);
        dialog.connected.connect(server_changed);
        changing = dialog;
        dialog.present(page);
    }

    private void server_changed(bool was_pulled, string problem) {
        said(problem == "" ? "%s is on its new server.".printf(project.label)
                           : "%s has a new server, but hasn't synced yet.".printf(project.label));
        if (was_pulled) pulled();
        refresh.begin();
    }

    internal void confirm_stopping() {
        var dialog = new Adw.AlertDialog("Stop Syncing %s?".printf(project.label), SyncText.stop_question(project));
        dialog.add_response("keep", "Keep Syncing");
        dialog.add_response("stop", "Stop Syncing");
        dialog.set_response_appearance("stop", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("keep");
        dialog.set_close_response("keep");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            confirming = null;
            if (response == "stop") stop_syncing.begin();
        }));
        confirming = dialog;
        dialog.present(page);
    }

    private async void stop_syncing() {
        if (working) return;
        working = true;
        render();
        try {
            yield api.set_project_git_remote(project.project_id, null);
            said("%s doesn't sync any more.".printf(project.label));
        } catch (Error e) {
            said("Couldn't stop syncing. %s".printf(e.message));
        }
        working = false;
        yield refresh();
        render();
    }
}

}
