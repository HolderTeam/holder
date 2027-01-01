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

    private const string LANGUAGE = "language";
    private const string LANGUAGE_TITLE = "Primary language";

    private const string ONLINE = "online-services";
    private const string ONLINE_TITLE = "Never use online services";

    private Settings settings;
    // What the daemon keeps. Null until it has answered, or when it can't do this yet.
    private Object? api;
    private PrimaryTranslationSettings? languages = null;
    private AiCloudAccess? access = null;
    private Project project;
    private Adw.PreferencesGroup? shown;
    // What trims whitespace, which does nothing while it is preserved in this project.
    private Gee.HashMap<string, Adw.ActionRow> trims = new Gee.HashMap<string, Adw.ActionRow>();

    internal Adw.Dialog? choosing { get; private set; }
    public Adw.PreferencesPage page { get; private set; }

    // The page lists other settings than before.
    public signal void changed();
    public signal void language_changed();
    public signal void cloud_access_changed();
    public signal void failed(string message);

    public OverridesSettings(Settings settings, Project project, Object? api = null) {
        this.api = api;
        this.settings = settings;
        this.project = project;
        page = new Adw.PreferencesPage() {
            name = "overrides", title = "Overrides", icon_name = "document-properties-symbolic",
            description = "Customise settings for this project without affecting other projects." +
                (project.is_home || project.is_only_here ? "" : " Other people in it keep their own settings.")
        };
        render(null);
        load_language.begin();
        load_access.begin();
    }

    private async void load_access() {
        var service = api as IAiCloudAccessApi;
        if (service == null) return;
        try {
            access = yield ((!) service).get_ai_cloud_access();
            if (!has_own_access()) return;
            render(null);
            changed();
        } catch (Error e) {
            debug("Could not load whether the project may use online services: %s", e.message);
        }
    }

    private bool has_own_access() {
        return access != null && ((!) access).projects.has_key(project.project_id);
    }

    // Null for [allowed] is as everywhere else.
    private async void save_access(bool? allowed, string focus_key) {
        var service = api as IAiCloudAccessApi;
        if (service == null) return;
        try {
            access = yield ((!) service).set_ai_cloud_access(project.project_id, allowed);
        } catch (Error e) {
            failed("Couldn't change whether online services may be used: %s".printf(e.message));
        }
        cloud_access_changed();
        render(focus_key);
        changed();
    }

    private async void load_language() {
        var primary = api as IPrimaryTranslationApi;
        if (primary == null || !(api is IProjectLanguageApi)) return;
        try {
            var answer = yield ((!) primary).get_primary_translation_settings();
            // Without a choice there is nothing to change.
            if (answer.project_languages == null || answer.supported_languages.length < 2) return;
            languages = answer;
            if (own_language() == null) return;
            render(null);
            changed();
        } catch (Error e) {
            debug("Could not load the project's language: %s", e.message);
        }
    }

    private string? own_language() {
        return languages == null ? null : ((!) languages).own_language(project.project_id);
    }

    private async void save_language(string? language, string focus_key) {
        var target = api as IProjectLanguageApi;
        if (target == null) return;
        try {
            languages = yield ((!) target).set_project_translation_language(project.project_id, language);
            language_changed();
        } catch (Error e) {
            failed("Couldn't change the language: %s".printf(e.message));
        }
        render(focus_key);
        changed();
    }

    public string summary() {
        var count = own_language() == null ? 0 : 1;
        if (has_own_access()) count++;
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
        var any = own_language() != null || has_own_access();
        if (own_language() != null) {
            var choice = new Gtk.DropDown.from_strings({}) { valign = Gtk.Align.CENTER };
            group.add(build_language_row(choice));
            if (focus_key == LANGUAGE) focus = choice;
        }
        if (has_own_access()) {
            var toggle = new Gtk.Switch() { valign = Gtk.Align.CENTER };
            group.add(build_access_row(toggle));
            if (focus_key == ONLINE) focus = toggle;
        }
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

    private Adw.ActionRow build_language_row(Gtk.DropDown choice) {
        var known = (!) languages;
        var names = new Gtk.StringList(null);
        uint selected = 0;
        for (int i = 0; i < known.supported_languages.length; i++) {
            names.append(PrimaryTranslationSettings.name_of(known.supported_languages[i]));
            if (known.supported_languages[i] == own_language()) selected = i;
        }
        choice.model = names;
        choice.selected = selected;
        choice.update_property(Gtk.AccessibleProperty.LABEL, LANGUAGE_TITLE, -1);
        choice.notify["selected"].connect(on_language_selected);
        var reset = new_reset_button(LANGUAGE, LANGUAGE_TITLE);
        reset.clicked.connect(on_language_reset);
        var row = new Adw.ActionRow() {
            title = LANGUAGE_TITLE, activatable_widget = choice,
            subtitle = "Everywhere else: " + PrimaryTranslationSettings.name_of(known.language)
        };
        row.add_suffix(choice);
        row.add_suffix(reset);
        return row;
    }

    private void on_language_selected(Object choice, ParamSpec pspec) {
        var selected = ((Gtk.DropDown) choice).selected;
        if (languages == null || selected >= ((!) languages).supported_languages.length) return;
        var language = ((!) languages).supported_languages[selected];
        if (language != own_language()) save_language.begin(language, LANGUAGE);
    }

    private void on_language_reset() {
        save_language.begin(null, "");
    }

    private Adw.ActionRow build_access_row(Gtk.Switch toggle) {
        toggle.active = !((!) access).allows(project.project_id);
        toggle.notify["active"].connect(on_access_toggled);
        var reset = new_reset_button(ONLINE, ONLINE_TITLE);
        reset.clicked.connect(on_access_reset);
        var row = new Adw.ActionRow() {
            title = ONLINE_TITLE, subtitle = "Everywhere else: " + value_text(!((!) access).allowed),
            activatable_widget = toggle
        };
        row.add_suffix(toggle);
        row.add_suffix(reset);
        return row;
    }

    private void on_access_toggled(Object toggle, ParamSpec pspec) {
        save_access.begin(!((Gtk.Switch) toggle).active, ONLINE);
    }

    private void on_access_reset() {
        save_access.begin(null, "");
    }

    private static Gtk.Button new_reset_button(string key, string title) {
        var reset = new Gtk.Button.with_label("Reset") {
            name = key, valign = Gtk.Align.CENTER, tooltip_text = "Use the setting in Preferences"
        };
        reset.update_property(Gtk.AccessibleProperty.LABEL, "Reset: " + title, -1);
        return reset;
    }

    // Handlers read the key from the widget's name: capturing it would hold this, which holds them.
    private Adw.ActionRow build_row(Choice choice, Gtk.Switch toggle) {
        toggle.name = choice.key;
        toggle.active = ProjectOverrides.get_boolean(settings, project.project_id, choice.key);
        toggle.notify["active"].connect(on_toggled);
        var reset = new_reset_button(choice.key, choice.title);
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
        if (languages != null) {
            var group_of_language = new Adw.PreferencesGroup() { title = "Languages" };
            group_of_language.add(build_language_choice());
            list.add(group_of_language);
        }
        if (access != null) {
            var group_of_assistant = new Adw.PreferencesGroup() { title = "Assistant" };
            group_of_assistant.add(build_access_choice());
            list.add(group_of_assistant);
        }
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

    private Adw.ActionRow build_language_choice() {
        var taken = own_language() != null;
        var row = new Adw.ActionRow() { title = LANGUAGE_TITLE, activatable = !taken, sensitive = !taken };
        if (taken) row.subtitle = "Already changed here";
        else row.subtitle = "Now: " + PrimaryTranslationSettings.name_of(((!) languages).language);
        row.activated.connect(on_language_chosen);
        return row;
    }

    // Like a switch, it starts as something else.
    private void on_language_chosen() {
        close_choosing();
        foreach (var language in ((!) languages).supported_languages) {
            if (language == ((!) languages).language) continue;
            save_language.begin(language, LANGUAGE);
            return;
        }
    }

    private Adw.ActionRow build_access_choice() {
        var taken = has_own_access();
        var row = new Adw.ActionRow() { title = ONLINE_TITLE, activatable = !taken, sensitive = !taken };
        if (taken) row.subtitle = "Already changed here";
        else row.subtitle = "Now: " + value_text(!((!) access).allowed);
        row.activated.connect(on_access_chosen);
        return row;
    }

    // Like a switch, it starts the other way round.
    private void on_access_chosen() {
        close_choosing();
        save_access.begin(!((!) access).allowed, ONLINE);
    }

    private void close_choosing() {
        if (choosing != null) ((!) choosing).close();
        choosing = null;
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
        close_choosing();
        render(key);
        changed();
    }
}

}
