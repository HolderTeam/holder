namespace HolderLinux {

// Preferences, under Sync: whether someone could lose this computer without losing their cards.
public class KeepSafeGroup : Adw.PreferencesGroup {
    private SyncOverview overview;
    private Adw.ActionRow copies_row = new Adw.ActionRow();
    private Adw.ActionRow file_row = new Adw.ActionRow();
    internal Gtk.Button set_up_btn { get; private set; }
    internal Gtk.Button save_file_btn { get; private set; }
    internal Adw.SwitchRow stay_row { get; private set; }

    public signal void set_up_requested();
    public signal void recovery_file_requested();

    public KeepSafeGroup(SyncOverview overview) {
        Object(title: "Keep Your Cards Safe");
        this.overview = overview;
        set_up_btn = new Gtk.Button.with_label("Set Up…") { valign = Gtk.Align.CENTER };
        set_up_btn.clicked.connect(() => { set_up_requested(); });
        copies_row.add_suffix(set_up_btn);
        save_file_btn = new Gtk.Button.with_label("Save…") { valign = Gtk.Align.CENTER };
        save_file_btn.clicked.connect(() => { recovery_file_requested(); });
        file_row.add_suffix(save_file_btn);
        add(copies_row);
        add(file_row);
        stay_row = new Adw.SwitchRow() {
            title = "Keep new projects only on this device", active = overview.new_projects_stay_here
        };
        stay_row.notify["active"].connect(() => { this.overview.new_projects_stay_here = stay_row.active; });
        add(stay_row);
        overview.changed.connect(render);
        render();
    }

    private void render() {
        stay_row.visible = overview.offers_new_projects;
        if (stay_row.visible) {
            stay_row.subtitle = "They won't sync to %s. If you lose this device, you lose your data."
                .printf(Markup.escape_text(SyncOverview.place_of((!) overview.home())));
        }
        var home_only_here = overview.gap() == SafetyGap.ONLY_HERE;
        var some_only_here = overview.any_only_here();
        if (home_only_here) {
            copies_row.title = "Only on this device";
            copies_row.subtitle = "If you lose this computer, you lose your cards. Holder can keep private copies on GitHub, " +
                                  "GitLab or another Git server.";
        } else if (!some_only_here && overview.any_not_sent()) {
            copies_row.title = "Some projects haven't been sent yet";
            copies_row.subtitle = "They have a server, but no copy there from this device. The list below says which.";
        } else {
            copies_row.title = some_only_here ? "Some projects are only on this device" : "Every project has a copy on a server";
            copies_row.subtitle = some_only_here
                ? "If you lose this computer, you lose the ones that say so below."
                : "Losing this computer doesn't lose what has synced.";
        }
        set_up_btn.label = home_only_here ? "Set Up…" : "Add Projects…";
        set_up_btn.visible = home_only_here || some_only_here;
        emphasise(set_up_btn, home_only_here);

        if (overview.has_recovery_file) {
            file_row.title = "Recovery file saved";
            file_row.subtitle = "It brings back all your synced projects on a new computer. Save a new one if you lose it.";
        } else {
            file_row.title = "No recovery file saved yet";
            file_row.subtitle = "One file that brings back all your synced projects on a new computer. Keep it somewhere else.";
        }
        save_file_btn.label = overview.has_recovery_file ? "Save Again…" : "Save…";
        emphasise(save_file_btn, overview.gap() == SafetyGap.NO_RECOVERY_FILE);
    }

    private static void emphasise(Gtk.Button button, bool wanted) {
        if (wanted) button.add_css_class("suggested-action");
        else button.remove_css_class("suggested-action");
    }
}

// Preferences, under Sync: bringing the person's cards to another device, or from one.
public class DevicesGroup : Adw.PreferencesGroup {
    internal Gtk.Button phone_btn { get; private set; }
    internal Gtk.Button import_btn { get; private set; }

    public signal void phone_requested();
    public signal void import_requested();

    public DevicesGroup(bool offers_phone) {
        Object(title: "Your Devices");
        phone_btn = new Gtk.Button.with_label("Add…") { valign = Gtk.Align.CENTER, tooltip_text = "Add your phone" };
        phone_btn.clicked.connect(() => { phone_requested(); });
        var phone = new Adw.ActionRow() {
            title = "Add your phone", subtitle = "Scan a code, and your projects follow", visible = offers_phone
        };
        phone.add_suffix(phone_btn);
        add(phone);
        import_btn = new Gtk.Button.with_label("Import…") {
            valign = Gtk.Align.CENTER, tooltip_text = "Import my existing data"
        };
        import_btn.clicked.connect(() => { import_requested(); });
        var import = new Adw.ActionRow() {
            title = "I already use Holder", subtitle = "Bring your projects here from another device"
        };
        import.add_suffix(import_btn);
        add(import);
    }
}

// Preferences, under Sync: every project here, and how its syncing is going.
public class ProjectSyncGroup : Adw.PreferencesGroup {
    private class ProjectRow : Adw.ActionRow {
        public Project project { get; private set; }
        public Gtk.Button sync_btn { get; private set; }
        public Gtk.Button settings_btn { get; private set; }
        private SyncOverview overview;

        public signal void settings_requested(string project_id);

        public ProjectRow(Project project, SyncOverview overview) {
            this.project = project;
            this.overview = overview;
            use_markup = false;
            sync_btn = new Gtk.Button.with_label("Sync Now") { valign = Gtk.Align.CENTER };
            sync_btn.clicked.connect(() => { this.overview.sync_now.begin(this.project); });
            add_suffix(sync_btn);
            settings_btn = new Gtk.Button.with_label("Settings…") { valign = Gtk.Align.CENTER };
            settings_btn.add_css_class("flat");
            settings_btn.clicked.connect(() => { settings_requested(this.project.project_id); });
            add_suffix(settings_btn);
            render();
        }

        public void render() {
            title = project.label;
            subtitle = overview.describe(project, new DateTime.now_utc().to_unix());
            sync_btn.visible = SyncOverview.is_behind(project);
            sync_btn.sensitive = !overview.is_syncing(project);
            settings_btn.update_property(Gtk.AccessibleProperty.LABEL, "Settings for %s".printf(project.label), -1);
        }
    }

    private SyncOverview overview;
    private uint looking = 0;
    private Gee.ArrayList<ProjectRow> rows = new Gee.ArrayList<ProjectRow>();
    private Adw.ActionRow missing_row = new Adw.ActionRow() { use_markup = false, visible = false };
    internal Gtk.Button missing_btn { get; private set; }

    public signal void settings_requested(string project_id);
    public signal void missing_requested();

    public ProjectSyncGroup(SyncOverview overview) {
        Object(title: "Projects");
        this.overview = overview;
        missing_btn = new Gtk.Button.with_label("Show…") {
            valign = Gtk.Align.CENTER, tooltip_text = "Show the projects that aren't on this device"
        };
        missing_btn.clicked.connect(() => { missing_requested(); });
        missing_row.add_suffix(missing_btn);
        add(missing_row);
        overview.changed.connect(render);
        map.connect(look_again);
        unmap.connect(stop_looking);
        render();
        overview.refresh.begin();
    }

    // Those of the person's projects that aren't here. The row is there without any too, to look for them.
    public void show_missing(Gee.Collection<MissingProject> missing) {
        if (missing.size == 0) missing_row.title = "Projects not on this device";
        else if (missing.size == 1) missing_row.title = "1 project isn't on this device";
        else missing_row.title = "%d projects aren't on this device".printf(missing.size);
        string[] names = {};
        foreach (var project in missing) names += MissingProjectsText.name(project);
        missing_row.subtitle = names.length == 0 ? "None: all your projects are here" : string.joinv(", ", names);
        missing_row.subtitle_lines = 2;
        missing_row.visible = true;
        render();
    }

    private void ask_for_settings(string project_id) {
        settings_requested(project_id);
    }

    // The daemon syncs by itself and doesn't say so.
    private void look_again() {
        stop_looking();
        looking = Timeout.add(SyncOverview.look_again_ms, () => {
            overview.refresh.begin();
            return Source.CONTINUE;
        });
    }

    private void stop_looking() {
        if (looking != 0) Source.remove(looking);
        looking = 0;
    }

    private void render() {
        var projects = overview.projects();
        var same = projects.size == rows.size;
        for (var i = 0; same && i < rows.size; i++) same = rows[i].project == projects[i];
        if (!same) {
            foreach (var row in rows) remove(row);
            rows.clear();
            remove(missing_row);
            foreach (var project in projects) {
                var row = new ProjectRow(project, overview);
                row.settings_requested.connect(ask_for_settings);
                rows.add(row);
                add(row);
            }
            add(missing_row);
        }
        foreach (var row in rows) row.render();
        visible = !rows.is_empty || missing_row.visible;
    }
}

}
