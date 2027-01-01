using GLib;

namespace HolderLinuxTests {

private class ProjectLanguageApi : Object, HolderLinux.IPrimaryTranslationApi, HolderLinux.IProjectLanguageApi {
    public Gee.HashMap<string, string>? own = new Gee.HashMap<string, string>();
    public bool fail;

    public async HolderLinux.PrimaryTranslationSettings get_primary_translation_settings() throws Error {
        return new HolderLinux.PrimaryTranslationSettings("en", { "en", "fr" }, own);
    }

    public async HolderLinux.PrimaryTranslationSettings set_project_translation_language(
        string project_id, string? language) throws Error {
        Idle.add(set_project_translation_language.callback);
        yield;
        if (fail) throw new IOError.FAILED("disk full");
        if (language == null) ((!) own).unset(project_id);
        else ((!) own)[project_id] = (!) language;
        return yield get_primary_translation_settings();
    }

    public async HolderLinux.PrimaryTranslationSettings set_primary_translation_language(string language) throws Error {
        assert_not_reached();
    }

    public async HolderLinux.AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id) throws Error {
        assert_not_reached();
    }

    public async Gee.ArrayList<HolderLinux.SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language) throws Error {
        assert_not_reached();
    }
}

private class CloudAccessApi : Object, HolderLinux.IAiCloudAccessApi {
    public HolderLinux.AiCloudAccess access = new HolderLinux.AiCloudAccess(true);
    public bool fail;

    public async HolderLinux.AiCloudAccess get_ai_cloud_access() throws Error {
        return access;
    }

    public async HolderLinux.AiCloudAccess set_ai_cloud_access(string? project_id, bool? allowed) throws Error {
        Idle.add(set_ai_cloud_access.callback);
        yield;
        if (fail) throw new IOError.FAILED("disk full");
        var own = new Gee.HashMap<string, bool>();
        if (allowed != null) own[(!) project_id] = (!) allowed;
        access = new HolderLinux.AiCloudAccess(access.allowed, own);
        return access;
    }
}

private void test_a_project_has_its_own_rule_for_online_services() {
    const string TITLE = "Never use online services";
    var api = new CloudAccessApi();
    foreach (var everywhere in new bool[] { true, false }) {
        api.access = new HolderLinux.AiCloudAccess(everywhere);
        var overrides = new HolderLinux.OverridesSettings(overrides_test_settings(), overrides_test_project("a", "Notes"), api);
        var looked_up = 0;
        var problem = "";
        overrides.cloud_access_changed.connect(() => { looked_up++; });
        overrides.failed.connect((message) => { problem = message; });
        var window = new Adw.Window() { content = overrides.page };
        window.present();
        av_settle();
        assert(overrides.summary() == "None");
        ((!) overrides_button(overrides.page, "Change a Setting…")).clicked();
        // It starts the other way round.
        ((!) overrides_row((!) overrides.choosing, TITLE)).activated();
        assert(wait_for_condition(() => overrides.summary() == "1 setting changed"));
        assert(api.access.allows("a") == !everywhere && looked_up == 1);
        var row = (!) overrides_row(overrides.page, TITLE);
        assert(row.subtitle == "Everywhere else: " + (everywhere ? "Off" : "On"));
        var toggle = (Gtk.Switch) row.activatable_widget;
        assert(toggle.active == everywhere);

        // One that can't be saved goes back, and says so.
        api.fail = true;
        toggle.active = !everywhere;
        assert(wait_for_condition(() => problem.contains("disk full")));
        toggle = (Gtk.Switch) ((!) overrides_row(overrides.page, TITLE)).activatable_widget;
        assert(toggle.active == everywhere);
        api.fail = false;
        ((!) overrides_button(overrides.page, "Reset")).clicked();
        assert(wait_for_condition(() => overrides.summary() == "None"));
        assert(api.access.allows("a") == everywhere);
        window.destroy();
        av_settle();
    }
}

private void test_a_project_has_its_own_language() {
    var api = new ProjectLanguageApi();
    var overrides = new HolderLinux.OverridesSettings(overrides_test_settings(), overrides_test_project("a", "Notes"), api);
    var looked_up = 0;
    var problem = "";
    overrides.language_changed.connect(() => { looked_up++; });
    overrides.failed.connect((message) => { problem = message; });
    var window = new Adw.Window() { content = overrides.page };
    window.present();
    av_settle();
    assert(overrides.summary() == "None");
    ((!) overrides_button(overrides.page, "Change a Setting…")).clicked();
    var offered = (!) overrides_row((!) overrides.choosing, "Primary language");
    assert(offered.subtitle == "Now: English");
    offered.activated();
    assert(wait_for_condition(() => overrides.summary() == "1 setting changed"));
    assert(((!) api.own)["a"] == "fr" && looked_up == 1);
    var row = (!) overrides_row(overrides.page, "Primary language");
    assert(row.subtitle == "Everywhere else: English");
    assert(((Gtk.DropDown) row.activatable_widget).selected == 1);

    // One that can't be saved goes back, and says so.
    api.fail = true;
    ((Gtk.DropDown) row.activatable_widget).selected = 0;
    assert(wait_for_condition(() => problem == "Couldn't change the language: disk full"));
    row = (!) overrides_row(overrides.page, "Primary language");
    assert(((Gtk.DropDown) row.activatable_widget).selected == 1 && looked_up == 1);

    // It can be the same as everywhere else, and stays that when the other changes.
    api.fail = false;
    ((Gtk.DropDown) row.activatable_widget).selected = 0;
    assert(wait_for_condition(() => ((!) api.own)["a"] == "en" && looked_up == 2));
    ((!) overrides_button(overrides.page, "Reset")).clicked();
    assert(wait_for_condition(() => overrides.summary() == "None" && ((!) api.own).is_empty));

    // An older Holder can't do it, so it isn't offered.
    api.own = null;
    var older = new HolderLinux.OverridesSettings(overrides_test_settings(), overrides_test_project("a", "Notes"), api);
    window.content = older.page;
    av_settle();
    ((!) overrides_button(older.page, "Change a Setting…")).clicked();
    assert(overrides_row((!) older.choosing, "Primary language") == null);
    window.destroy();
    av_settle();
}

private Settings overrides_test_settings() {
    return new Settings.with_backend(HolderLinux.AppSettings.SCHEMA_ID, SettingsBackend.memory_settings_backend_new());
}

private HolderLinux.Project overrides_test_project(string id, string name) {
    return new HolderLinux.Project(id, name, "encrypted_git", "/tmp/" + id, 1, 1);
}

private Adw.ActionRow? overrides_row(Gtk.Widget parent, string title) {
    foreach (var widget in av_descendants(parent)) {
        var row = widget as Adw.ActionRow;
        if (row != null && ((!) row).title == title) return row;
    }
    return null;
}

private Gtk.Button? overrides_button(Gtk.Widget parent, string label) {
    foreach (var widget in av_descendants(parent)) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).label == label) return button;
    }
    return null;
}

private void test_a_project_keeps_its_own_choices() {
    var settings = overrides_test_settings();
    var lines = HolderLinux.AppSettings.KEY_HIDE_LINE_NUMBERS;
    var spelling = HolderLinux.AppSettings.KEY_TURN_OFF_SPELL_CHECKING;
    HolderLinux.ProjectOverrides.set_boolean(settings, "a", lines, true);
    HolderLinux.ProjectOverrides.set_boolean(settings, "a", spelling, false);
    HolderLinux.ProjectOverrides.set_boolean(settings, "b", spelling, true);
    assert(HolderLinux.ProjectOverrides.get_boolean(settings, "a", lines));
    assert(!HolderLinux.ProjectOverrides.get_boolean(settings, "b", lines));
    assert(!HolderLinux.ProjectOverrides.get_boolean(settings, null, lines));

    // A choice stays when the app's setting changes, also when they are the same for a while.
    settings.set_boolean(spelling, true);
    assert(!HolderLinux.ProjectOverrides.get_boolean(settings, "a", spelling));
    assert(HolderLinux.ProjectOverrides.get_boolean(settings, "c", spelling));

    HolderLinux.ProjectOverrides.reset(settings, "a", spelling);
    assert(HolderLinux.ProjectOverrides.get_boolean(settings, "a", spelling));
    assert(HolderLinux.ProjectOverrides.has(settings, "a", lines) && HolderLinux.ProjectOverrides.has(settings, "b", spelling));
    HolderLinux.ProjectOverrides.reset(settings, "a", lines);
    HolderLinux.ProjectOverrides.reset(settings, "b", spelling);
    HolderLinux.ProjectOverrides.reset(settings, "b", spelling);
    assert(settings.get_value(HolderLinux.ProjectOverrides.KEY).n_children() == 0);
}

private void test_only_what_differs_is_listed() {
    var settings = overrides_test_settings();
    var spelling = HolderLinux.AppSettings.KEY_TURN_OFF_SPELL_CHECKING;
    var overrides = new HolderLinux.OverridesSettings(settings, overrides_test_project("a", "Fish & Chips"));
    var changes = 0;
    overrides.changed.connect(() => { changes++; });
    var window = new Adw.Window() { content = overrides.page };
    window.set_default_size(700, 700);
    window.present();
    assert(overrides.summary() == "None");
    assert(overrides.page.description == "Customise settings for this project without affecting other projects.");
    assert(overrides_row(overrides.page, "Turn off spell checking") == null);

    ((!) overrides_button(overrides.page, "Change a Setting…")).clicked();
    assert(((!) overrides.choosing).title == "Only in Fish & Chips");
    var offered = (!) overrides_row((!) overrides.choosing, "Turn off spell checking");
    assert(offered.subtitle == "Now: Off");
    offered.activated();
    // Added to be different.
    assert(HolderLinux.ProjectOverrides.get_boolean(settings, "a", spelling) && !settings.get_boolean(spelling));
    assert(changes == 1 && overrides.summary() == "1 setting changed" && overrides.choosing == null);
    var row = (!) overrides_row(overrides.page, "Turn off spell checking");
    assert(row.subtitle == "Everywhere else: Off");
    var toggle = (Gtk.Switch) row.activatable_widget;
    assert(toggle.active);
    toggle.active = false;
    assert(HolderLinux.ProjectOverrides.has(settings, "a", spelling));
    assert(!HolderLinux.ProjectOverrides.get_boolean(settings, "a", spelling));

    // It can't be added twice.
    ((!) overrides_button(overrides.page, "Change Another Setting…")).clicked();
    assert(!((!) overrides_row((!) overrides.choosing, "Turn off spell checking")).sensitive);
    ((!) overrides_row((!) overrides.choosing, "Hide line numbers")).activated();
    assert(overrides.summary() == "2 settings changed");

    ((!) overrides_button((!) overrides_row(overrides.page, "Turn off spell checking"), "Reset")).clicked();
    assert(!HolderLinux.ProjectOverrides.has(settings, "a", spelling));
    ((!) overrides_button(overrides.page, "Reset")).clicked();
    assert(overrides.summary() == "None" && overrides_button(overrides.page, "Change a Setting…") != null);
    window.destroy();
    av_settle();
}

private void test_trimming_does_nothing_while_whitespace_is_preserved() {
    var settings = overrides_test_settings();
    var preserve = HolderLinux.AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE;
    settings.set_boolean(preserve, true);
    HolderLinux.ProjectOverrides.set_boolean(settings, "a", HolderLinux.AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS, true);
    var overrides = new HolderLinux.OverridesSettings(settings, overrides_test_project("a", "Notes"));
    var window = new Adw.Window() { content = overrides.page };
    window.present();
    var trim = (!) overrides_row(overrides.page, "Trim two-space hard breaks");
    assert(trim.subtitle == HolderLinux.OverridesSettings.DOES_NOTHING);
    assert(!((!) trim.activatable_widget).sensitive && ((!) overrides_button(trim, "Reset")).sensitive);
    ((!) overrides_button(overrides.page, "Change Another Setting…")).clicked();
    assert(!((!) overrides_row((!) overrides.choosing, "Trim trailing whitespace in code")).sensitive);

    // It counts again once this project doesn't preserve it, whatever the others do.
    ((!) overrides_row((!) overrides.choosing, "Preserve trailing whitespace")).activated();
    trim = (!) overrides_row(overrides.page, "Trim two-space hard breaks");
    assert(((!) trim.activatable_widget).sensitive && trim.subtitle == "Everywhere else: Off");
    var preserved = (Gtk.Switch) ((!) overrides_row(overrides.page, "Preserve trailing whitespace")).activatable_widget;
    assert(!preserved.active);
    preserved.active = true;
    assert(!((!) trim.activatable_widget).sensitive);
    window.destroy();
    av_settle();
}

private void test_preferences_says_which_projects_differ() {
    var settings = overrides_test_settings();
    foreach (var choice in HolderLinux.OverridesSettings.choices())
        HolderLinux.ProjectOverrides.set_boolean(settings, "a", choice.key, true);
    var buffer = new GtkSource.Buffer(null);
    var view = new GtkSource.View.with_buffer(buffer);
    HolderLinux.Project[] projects = { overrides_test_project("b", "Other"), overrides_test_project("a", "Fish & Chips") };
    var dialog = new HolderLinux.PreferencesDialog(buffer, view, null, settings, new HolderLinux.EditorFontStyle(view),
                                                   null, null, {}, projects);
    var window = new Adw.Window();
    window.present();
    dialog.present(window);
    assert(wait_for_condition(() => dialog.get_mapped()));
    // Every setting that a project can change is in Preferences, under the same name.
    foreach (var choice in HolderLinux.OverridesSettings.choices()) {
        assert(overrides_row(dialog, choice.title) != null);
    }
    assert(overrides_row(dialog, "Other: On") == null && overrides_row(dialog, "Other: Off") == null);
    var asked = "";
    dialog.overrides_requested.connect((project_id) => { asked = project_id; });
    ((!) overrides_row(dialog, "Fish & Chips: On")).activated();
    assert(asked == "a");
    // A hidden setting takes its projects along, or they would seem to belong to the one above.
    int listed = 0;
    foreach (var preserving in new bool[] { false, true }) {
        ((Adw.SwitchRow) overrides_row(dialog, "Preserve trailing whitespace")).active = preserving;
        int count = 0;
        dialog.show_category("editor");
        foreach (var widget in av_descendants(dialog)) {
            var row = widget as Adw.ActionRow;
            if (row != null && ((!) row).title == "Fish & Chips: On" && ((!) row).visible) count++;
        }
        assert(preserving ? count == listed - 2 : count > 2);
        listed = count;
    }
    window.destroy();
    av_settle();
}

public void register_overrides_settings_tests() {
    var prefix = "/app-views/overrides/";
    av_add_test(prefix + "store", test_a_project_keeps_its_own_choices);
    av_add_test(prefix + "page", test_only_what_differs_is_listed);
    av_add_test(prefix + "language", test_a_project_has_its_own_language);
    av_add_test(prefix + "online-services", test_a_project_has_its_own_rule_for_online_services);
    av_add_test(prefix + "trimming", test_trimming_does_nothing_while_whitespace_is_preserved);
    av_add_test(prefix + "preferences", test_preferences_says_which_projects_differ);
}

}
