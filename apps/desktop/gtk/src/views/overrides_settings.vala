namespace HolderLinux {

// Project Settings → Overrides: the app settings that somebody has differently in one project. Only
// those are listed, so that most projects have an empty page.
public class OverridesSettings : Object {
    internal class Choice {
        public string key;
        public string title;
        public string group;

        public Choice(string key, string title, string group) {
            this.key = key;
            this.title = title;
            this.group = group;
        }
    }

    // Everything that a project can have differently, named and grouped as in Preferences.
    internal static Choice[] choices() {
        return {
            new Choice(AppSettings.KEY_HIDE_LINE_NUMBERS, "Hide line numbers", "Editor"),
            new Choice(AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS, "Show inline image previews", "Editor"),
            new Choice(AppSettings.KEY_TURN_OFF_SPELL_CHECKING, "Turn off spell checking", "Editor"),
            new Choice(AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE, "Preserve trailing whitespace", "Whitespace"),
            new Choice(AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS, "Trim two-space hard breaks", "Whitespace"),
            new Choice(AppSettings.KEY_TRIM_WHITESPACE_IN_CODE_BLOCKS, "Trim trailing whitespace in code", "Whitespace"),
            new Choice(AppSettings.KEY_NO_PLAINTEXT_RECOVERY_FILES, "Don't keep copies of unsaved cards", "Privacy")
        };
    }

    internal const string DOES_NOTHING = "Does nothing while trailing whitespace is preserved";

    private Settings settings;
    private Project project;
    private Adw.PreferencesGroup? shown;
    // What trims whitespace, which does nothing while it is preserved in this project.
    private Gee.HashMap<string, Adw.ActionRow> trims = new Gee.HashMap<string, Adw.ActionRow>();

    internal Adw.Dialog? choosing { get; private set; }
    public Adw.PreferencesPage page { get; private set; }

    // The page lists other settings than before.
    public signal void changed();

    public OverridesSettings(Settings settings, Project project) {
        this.settings = settings;
        this.project = project;
        page = new Adw.PreferencesPage() {
            name = "overrides", title = "Overrides", icon_name = "document-properties-symbolic",
            description = "Customise settings for this project without affecting other projects." +
                (project.is_home || project.is_only_here ? "" : " Other people in it keep their own settings.")
        };
        render(null);
    }

    public string summary() {
        var count = 0;
        foreach (var choice in choices()) {
            if (ProjectOverrides.has(settings, project.project_id, choice.key)) count++;
        }
        if (count == 0) return "None";
        return count == 1 ? "1 setting changed" : "%d settings changed".printf(count);
    }

    internal static string value_text(bool on) {
        return on ? "On" : "Off";
    }

    private void render(string? focus_key) {
        if (shown != null) page.remove((!) shown);
        trims.clear();
        var group = new Adw.PreferencesGroup();
        Gtk.Widget? focus = null;
        var any = false;
        foreach (var choice in choices()) {
            if (!ProjectOverrides.has(settings, project.project_id, choice.key)) continue;
            any = true;
            var toggle = new Gtk.Switch() { valign = Gtk.Align.CENTER };
            group.add(build_row(choice, toggle));
            if (choice.key == focus_key) focus = toggle;
        }
        var add = new Gtk.Button.with_label(any ? "Change Another Setting…" : "Change a Setting…") {
            halign = any ? Gtk.Align.START : Gtk.Align.CENTER, margin_top = 12
        };
        add.clicked.connect(choose);
        if (any) {
            group.add(add);
        } else {
            var same = new Adw.StatusPage() {
                title = "Same as Your Other Projects",
                description = Markup.escape_text("%s uses your choices in Preferences.".printf(project.label)),
                child = add
            };
            same.add_css_class("compact");
            group.add(same);
        }
        show_which_trim();
        page.add(group);
        shown = group;
        if (focus_key != null) (focus ?? add).grab_focus();
    }

    // Handlers read the key from the widget's name: capturing it would hold this, which holds them.
    private Adw.ActionRow build_row(Choice choice, Gtk.Switch toggle) {
        toggle.name = choice.key;
        toggle.active = ProjectOverrides.get_boolean(settings, project.project_id, choice.key);
        toggle.notify["active"].connect(on_toggled);
        var reset = new Gtk.Button.with_label("Reset") {
            name = choice.key, valign = Gtk.Align.CENTER, tooltip_text = "Use the setting in Preferences"
        };
        reset.update_property(Gtk.AccessibleProperty.LABEL, "Reset: " + choice.title, -1);
        reset.clicked.connect(on_reset);
        var row = new Adw.ActionRow() {
            title = choice.title, subtitle = "Everywhere else: " + value_text(settings.get_boolean(choice.key)),
            activatable_widget = toggle
        };
        row.add_suffix(toggle);
        row.add_suffix(reset);
        if (trims_whitespace(choice.key)) trims[choice.key] = row;
        return row;
    }

    private static bool trims_whitespace(string key) {
        return key == AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS ||
            key == AppSettings.KEY_TRIM_WHITESPACE_IN_CODE_BLOCKS;
    }

    private bool does_nothing(string key) {
        return trims_whitespace(key) &&
            ProjectOverrides.get_boolean(settings, project.project_id, AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE);
    }

    private void show_which_trim() {
        foreach (var trim in trims.entries) {
            var nothing = does_nothing(trim.key);
            ((!) trim.value.activatable_widget).sensitive = !nothing;
            if (nothing) trim.value.subtitle = DOES_NOTHING;
            else trim.value.subtitle = "Everywhere else: " + value_text(settings.get_boolean(trim.key));
        }
    }

    private void on_toggled(Object toggle, ParamSpec pspec) {
        var changed_switch = (Gtk.Switch) toggle;
        ProjectOverrides.set_boolean(settings, project.project_id, changed_switch.name, changed_switch.active);
        show_which_trim();
    }

    private void on_reset(Gtk.Button button) {
        ProjectOverrides.reset(settings, project.project_id, button.name);
        render("");
        changed();
    }

    private void choose() {
        var list = new Adw.PreferencesPage();
        Adw.PreferencesGroup? group = null;
        foreach (var choice in choices()) {
            if (group == null || ((!) group).title != choice.group) {
                group = new Adw.PreferencesGroup() { title = choice.group };
                list.add((!) group);
            }
            ((!) group).add(build_choice(choice));
        }
        var view = new Adw.ToolbarView() { content = list };
        view.add_top_bar(new Adw.HeaderBar());
        choosing = new Adw.Dialog() {
            title = "Only in %s".printf(project.label), content_width = 460, content_height = 620,
            width_request = 340, child = view
        };
        ((!) choosing).present(page);
    }

    private Adw.ActionRow build_choice(Choice choice) {
        var taken = ProjectOverrides.has(settings, project.project_id, choice.key);
        var nothing = does_nothing(choice.key);
        var row = new Adw.ActionRow() {
            name = choice.key, title = choice.title, activatable = !taken && !nothing, sensitive = !taken && !nothing
        };
        if (taken) row.subtitle = "Already changed here";
        else if (nothing) row.subtitle = DOES_NOTHING;
        else row.subtitle = "Now: " + value_text(settings.get_boolean(choice.key));
        row.activated.connect(on_chosen);
        return row;
    }

    // It is added to be different, so it starts the other way round.
    private void on_chosen(Adw.ActionRow row) {
        var key = row.name;
        ProjectOverrides.set_boolean(settings, project.project_id, key, !settings.get_boolean(key));
        if (choosing != null) ((!) choosing).close();
        choosing = null;
        render(key);
        changed();
    }
}

}
