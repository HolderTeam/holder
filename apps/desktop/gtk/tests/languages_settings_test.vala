using HolderLinuxTests;

private class GermanLanguageApi : Object, HolderLinux.ILanguagePackApi {
    public int scan_installs;
    public int translation_installs;
    public bool scans_ready = false;
    public bool scans_unknown = false;
    public bool translation_supported = true;
    public bool fail_first_translation_install = true;
    public bool timeout_first_translation_poll = false;
    public int translation_polls;
    public bool delay_poll;
    public SourceFunc? finish_poll;

    public bool offer_italian;
    public int italian_installs;

    public async Gee.ArrayList<HolderLinux.LanguagePackState> list_language_packs(
            HolderLinux.LanguagePackKind kind) throws Error {
        var packs = new Gee.ArrayList<HolderLinux.LanguagePackState>();
        if (kind == HolderLinux.LanguagePackKind.OCR) {
            if (scans_unknown) throw new IOError.FAILED("The list of scans didn't load.");
            var status = scans_ready || scan_installs > 0 ? "installed" : "available";
            packs.add(new HolderLinux.LanguagePackState("deu", status, 100));
            return packs;
        }
        if (!translation_supported) return packs;
        if (offer_italian) {
            packs.add(new HolderLinux.LanguagePackState("it-en", italian_installs > 0 ? "installed" : "available",
                                                        500, 0, null, "it", "Italian", "en"));
        }
        var accepted_install = translation_installs > (fail_first_translation_install ? 1 : 0);
        if (accepted_install) {
            translation_polls++;
            if (timeout_first_translation_poll && translation_polls == 1) {
                throw new IOError.TIMED_OUT("Timed out checking the translation download");
            }
        }
        packs.add(new HolderLinux.LanguagePackState("de-en", accepted_install ? "installed" : "available",
                                                    200, 0, null, "de", "German", "en"));
        if (delay_poll) {
            finish_poll = list_language_packs.callback;
            yield;
        }
        return packs;
    }

    public async HolderLinux.LanguagePackState install_language_pack(HolderLinux.LanguagePackKind kind,
                                                                       string id) throws Error {
        if (kind == HolderLinux.LanguagePackKind.OCR) {
            assert(id == "deu");
            scan_installs++;
            return new HolderLinux.LanguagePackState("deu", "installed", 100);
        }
        if (id == "it-en" && offer_italian) {
            italian_installs++;
            return new HolderLinux.LanguagePackState(id, "installing", 500, 100, null, "it", "Italian", "en");
        }
        assert(id == "de-en");
        translation_installs++;
        if (fail_first_translation_install && translation_installs == 1) {
            return new HolderLinux.LanguagePackState(id, "failed", 200, 0, "Download failed", "de", "German", "en");
        }
        return new HolderLinux.LanguagePackState(id, "installing", 200, 100, null, "de", "German", "en");
    }
}

private class PrimaryLanguageApi : GermanLanguageApi, HolderLinux.IPrimaryTranslationApi, HolderLinux.ITranslationGpuApi {
    public string primary = "en";
    public Gee.HashMap<string, string> own = new Gee.HashMap<string, string>();
    public int writes;

    public async HolderLinux.PrimaryTranslationSettings get_primary_translation_settings() throws Error {
        return new HolderLinux.PrimaryTranslationSettings(primary, {"en", "fr"}, own);
    }

    public async HolderLinux.PrimaryTranslationSettings set_primary_translation_language(string language) throws Error {
        if (fail_saves) throw new IOError.FAILED("disk full");
        primary = language;
        writes++;
        return new HolderLinux.PrimaryTranslationSettings(primary, {"en", "fr"});
    }

    public async HolderLinux.AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id
    ) throws Error {
        return new HolderLinux.AutomaticPdfTranslationNeeds({}, {});
    }

    public async Gee.ArrayList<HolderLinux.SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language
    ) throws Error {
        return new Gee.ArrayList<HolderLinux.SavedPdfTranslation>();
    }

    public bool gpu_available = true;
    public bool gpu_enabled;
    public bool fail_saves;

    public async HolderLinux.TranslationGpuSettings get_translation_gpu_settings() throws Error {
        return new HolderLinux.TranslationGpuSettings(gpu_enabled, gpu_available);
    }

    public async HolderLinux.TranslationGpuSettings set_translation_gpu_enabled(bool enabled) throws Error {
        if (fail_saves) throw new IOError.FAILED("disk full");
        gpu_enabled = enabled;
        return new HolderLinux.TranslationGpuSettings(gpu_enabled, gpu_available);
    }
}

private void settle() {
    while (MainContext.default().iteration(false)) {}
}

private Gee.ArrayList<Gtk.Widget> descendants(Gtk.Widget root) {
    var found = new Gee.ArrayList<Gtk.Widget>();
    for (var child = root.get_first_child(); child != null; child = child.get_next_sibling()) {
        found.add(child);
        found.add_all(descendants(child));
    }
    return found;
}

private Adw.PreferencesGroup group(HolderLinux.LanguagesSettings view, string title) {
    foreach (var widget in descendants(view.page)) {
        if (widget is Adw.PreferencesGroup && ((Adw.PreferencesGroup) widget).title == title)
            return (Adw.PreferencesGroup) widget;
    }
    assert_not_reached();
}

private Adw.ActionRow? find_row(Gtk.Widget root, string title) {
    foreach (var widget in descendants(root)) {
        if (widget is Adw.ActionRow && ((Adw.ActionRow) widget).title == title) return (Adw.ActionRow) widget;
    }
    return null;
}

private Gtk.Button button(Adw.ActionRow row) {
    foreach (var widget in descendants(row)) {
        if (widget is Gtk.Button) return (Gtk.Button) widget;
    }
    assert_not_reached();
}

// Activates the view as showing its page does, without presenting a native window.
private HolderLinux.LanguagesSettings open_view(HolderLinux.ILanguagePackApi api) {
    var view = new HolderLinux.LanguagesSettings();
    view.set_api_client(api);
    view.set_active(true);
    return view;
}

private Adw.ActionRow wait_for_row(HolderLinux.LanguagesSettings view, string group_title, string name) {
    var languages = group(view, group_title);
    assert(wait_for_condition(() => find_row(languages, name) != null));
    return (!) find_row(languages, name);
}

private const string LANGUAGES = "Languages";

private void test_primary_language_loads_and_saves() {
    var api = new PrimaryLanguageApi();
    var view = open_view(api);
    string? message = null;
    view.failed.connect((text) => message = text);
    var row = (Adw.ComboRow) wait_for_row(view, "Translation", "Primary language");
    assert(wait_for_condition(() => row.visible && row.selected == 0));
    assert(api.writes == 0);
    row.selected = 1;
    assert(wait_for_condition(() => api.primary == "fr" && row.sensitive));
    view.refresh();
    settle();
    assert(row.selected == 1 && api.writes == 1 && message == null);

    api.fail_saves = true;
    row.selected = 0;
    assert(wait_for_condition(() => message != null));
    assert("disk full" in message && row.selected == 1 && api.primary == "fr");
    view.set_active(false);
}

private void test_projects_with_their_own_language_are_listed() {
    var api = new PrimaryLanguageApi();
    api.own["a"] = "fr";
    api.own["gone"] = "fr";
    var view = open_view(api);
    HolderLinux.Project[] projects = {
        new HolderLinux.Project("a", "Fish & Chips", "encrypted_git", "/tmp/a", 1, 1),
        new HolderLinux.Project("b", "Other", "encrypted_git", "/tmp/b", 1, 1)
    };
    view.show_projects(projects);
    var row = wait_for_row(view, "Translation", "Fish & Chips: French");
    var asked = "";
    view.overrides_requested.connect((project_id) => { asked = project_id; });
    row.activated();
    assert(asked == "a");
    var listed = 0;
    foreach (var widget in descendants(view.page)) if (widget is HolderLinux.ProjectOverrideRow) listed++;
    assert(listed == 1);

    // It's gone once the project uses the primary language again.
    api.own.unset("a");
    view.refresh();
    assert(wait_for_condition(() => find_row(view.page, "Fish & Chips: French") == null));
    view.set_active(false);
}

private void test_gpu_is_offered_only_where_it_works() {
    var api = new PrimaryLanguageApi();
    var view = open_view(api);
    settle();
    assert(!view.gpu_row.visible);

    view.offers_gpu = true;
    api.gpu_available = false;
    view.refresh();
    settle();
    assert(!view.gpu_row.visible);

    api.gpu_available = true;
    view.refresh();
    assert(wait_for_condition(() => view.gpu_row.visible));
    assert(!view.gpu_row.active);
    view.gpu_row.active = true;
    assert(wait_for_condition(() => api.gpu_enabled && view.gpu_row.sensitive));

    string? message = null;
    view.failed.connect((text) => message = text);
    api.fail_saves = true;
    view.gpu_row.active = false;
    assert(wait_for_condition(() => message != null && view.gpu_row.sensitive));
    assert(view.gpu_row.active && api.gpu_enabled);
    view.set_active(false);
}

private void test_adding_a_language_gets_everything_it_needs() {
    var api = new GermanLanguageApi();
    var view = open_view(api);
    var german = wait_for_row(view, LANGUAGES, "German");
    // One language and one size, for reading its scans and for translating it.
    assert(wait_for_condition(() => "300" in german.subtitle && button(german).label == "Add"));
    int rows = 0;
    foreach (var widget in descendants(view.page)) {
        if (widget is Adw.ActionRow && ((Adw.ActionRow) widget).title == "German") rows++;
    }
    assert(rows == 1 && api.scan_installs == 0 && api.translation_installs == 0);

    button(german).clicked();
    assert(!button(german).visible && german.subtitle == "Downloading…");
    assert(wait_for_condition(() => german.subtitle == "Download failed"));
    assert(api.scan_installs == 1 && api.translation_installs == 1);
    // Only what failed is fetched again.
    assert(button(german).label == "Try Again");
    button(german).clicked();
    assert(wait_for_condition(() => german.subtitle == "Downloading… 50%"));
    assert(wait_for_condition(() => german.subtitle == "Ready"));
    assert(!button(german).visible);
    assert(api.scan_installs == 1 && api.translation_installs == 2);
    view.set_active(false);
}

private void test_a_language_can_be_partly_there() {
    // The system can already read German scans.
    var api = new GermanLanguageApi() { scans_ready = true, fail_first_translation_install = false };
    var view = open_view(api);
    var german = wait_for_row(view, LANGUAGES, "German");
    assert(wait_for_condition(() => german.subtitle.has_prefix("Partly added.") && "200" in german.subtitle));
    button(german).clicked();
    assert(wait_for_condition(() => german.subtitle == "Ready"));
    assert(api.scan_installs == 0 && api.translation_installs == 1);
    view.set_active(false);

    // It can be read in scans, but not translated.
    var other = new GermanLanguageApi() { translation_supported = false };
    var scans_only = open_view(other);
    var row = wait_for_row(scans_only, LANGUAGES, "German");
    assert("100" in row.subtitle);
    button(row).clicked();
    assert(wait_for_condition(() => row.subtitle == "Ready"));
    assert(other.scan_installs == 1 && other.translation_installs == 0);
    scans_only.set_active(false);

    // Holder couldn't find out about scans, which only matters for German.
    var unsure = new GermanLanguageApi() {
        scans_unknown = true, offer_italian = true, italian_installs = 1, fail_first_translation_install = false
    };
    var half_known = open_view(unsure);
    var german_row = wait_for_row(half_known, LANGUAGES, "German");
    button(german_row).clicked();
    assert(wait_for_condition(() => german_row.subtitle.has_prefix("Couldn't check")));
    assert(wait_for_row(half_known, LANGUAGES, "Italian").subtitle == "Ready");
    unsure.scans_unknown = false;
    half_known.refresh();
    assert(wait_for_condition(() => german_row.subtitle.has_prefix("Partly added.")));
    half_known.set_active(false);
}

private void test_a_document_finds_the_language_it_needs() {
    var api = new GermanLanguageApi();
    api.offer_italian = true;
    var view = new HolderLinux.LanguagesSettings();
    Gtk.Widget? found = null;
    view.language_found.connect((row) => found = row);
    view.set_api_client(api);
    view.find_language("it");
    assert(found == null);
    view.set_active(true);
    assert(wait_for_condition(() => found != null));
    assert(((Adw.ActionRow) found).title == "Italian");

    // Once the list is known, it is found straight away.
    view.find_language("de");
    assert(((Adw.ActionRow) found).title == "German");
    view.set_active(false);
}

private void test_download_during_progress_poll() {
    var api = new GermanLanguageApi();
    api.offer_italian = true;
    api.fail_first_translation_install = false;
    var view = open_view(api);
    var german = wait_for_row(view, LANGUAGES, "German");
    var italian = wait_for_row(view, LANGUAGES, "Italian");
    button(german).clicked();
    assert(wait_for_condition(() => german.subtitle == "Downloading… 50%"));
    api.delay_poll = true;
    view.refresh();
    assert(wait_for_condition(() => api.finish_poll != null));
    button(italian).clicked();
    assert(wait_for_condition(() => italian.subtitle == "Downloading… 20%"));
    assert(api.italian_installs == 1);
    api.delay_poll = false;
    api.finish_poll();
    // The older answer doesn't put Italian back among the languages to download.
    assert(!button(italian).visible && italian.subtitle == "Downloading… 20%");
    assert(wait_for_condition(() => italian.subtitle == "Ready"));
    // The rows were updated, not replaced, so they keep the focus.
    assert(find_row(view.page, "Italian") == italian);
    view.set_active(false);
}

private void test_download_recovers_after_a_status_timeout() {
    var api = new GermanLanguageApi();
    api.fail_first_translation_install = false;
    api.timeout_first_translation_poll = true;
    var view = open_view(api);
    var row = wait_for_row(view, LANGUAGES, "German");
    var languages = group(view, LANGUAGES);
    var normal = languages.description;
    button(row).clicked();
    assert(wait_for_condition(() => "Couldn’t check download progress." in languages.description, 8000));
    assert(row.subtitle == "Downloading… 50%" && !button(row).visible);
    assert(wait_for_condition(() => row.subtitle == "Ready", 8000));
    assert(languages.description == normal);
    assert(api.translation_polls == 2 && api.translation_installs == 1);
    view.set_active(false);
}

private void test_languages_load_before_their_page_is_shown() {
    var api = new PrimaryLanguageApi();
    var view = new HolderLinux.LanguagesSettings() { offers_gpu = true };
    int changes = 0;
    view.rows_changed.connect(() => changes++);
    view.set_api_client(api);
    settle();
    assert(find_row(view.page, "German") == null && changes == 0);

    view.load();
    wait_for_row(view, LANGUAGES, "German");
    assert(wait_for_condition(() => view.gpu_row.visible && group(view, "Translation").visible));
    settle();
    assert(changes > 0);
    // The same rows again don't restart a search.
    changes = 0;
    view.load();
    settle();
    assert(changes == 0);
    view.set_api_client(null);
    assert(changes > 0);
}

private void test_a_download_is_followed_after_the_page_closes() {
    var api = new GermanLanguageApi() { fail_first_translation_install = false };
    var view = open_view(api);
    int finished = 0;
    view.automatic_translation_settings_changed.connect(() => finished++);
    var row = wait_for_row(view, LANGUAGES, "German");
    button(row).clicked();
    assert(wait_for_condition(() => row.subtitle == "Downloading… 50%"));
    view.set_active(false);
    assert(finished == 0);
    assert(wait_for_condition(() => finished == 1, 4000));
    assert(row.subtitle == "Ready");
}

private void test_disconnecting_clears_the_languages() {
    var view = open_view(new PrimaryLanguageApi());
    wait_for_row(view, LANGUAGES, "German");
    assert(wait_for_condition(() => group(view, "Translation").visible));
    view.set_api_client(null);
    assert(find_row(view.page, "German") == null);
    assert(!group(view, "Translation").visible);
    assert("once Holder is connected" in group(view, LANGUAGES).description);
    view.set_active(false);
}

public static int main(string[] args) {
    Test.init(ref args);
    if (!Gtk.init_check()) {
        stdout.printf("Skipping languages settings tests: GTK display is unavailable.\n");
        return 0;
    }
    Adw.init();

    Test.add_func("/languages-settings/projects", test_projects_with_their_own_language_are_listed);
    Test.add_func("/languages-settings/primary", test_primary_language_loads_and_saves);
    Test.add_func("/languages-settings/locale-primary", () => {
        string[] supported = { "en", "fr" };
        assert(HolderLinux.primary_language_from_locales({ "de_DE.UTF-8", "fr_CA.UTF-8", "en" }, supported) == "fr");
        assert(HolderLinux.primary_language_from_locales({ "en_GB", "fr_CA" }, supported) == "en");
        assert(HolderLinux.primary_language_from_locales({ "de_DE", "C" }, supported) == null);
    });
    Test.add_func("/languages-settings/gpu", test_gpu_is_offered_only_where_it_works);
    Test.add_func("/languages-settings/add", test_adding_a_language_gets_everything_it_needs);
    Test.add_func("/languages-settings/partly-there", test_a_language_can_be_partly_there);
    Test.add_func("/languages-settings/find", test_a_document_finds_the_language_it_needs);
    Test.add_func("/languages-settings/download-during-poll", test_download_during_progress_poll);
    Test.add_func("/languages-settings/status-timeout", test_download_recovers_after_a_status_timeout);
    Test.add_func("/languages-settings/load-before-shown", test_languages_load_before_their_page_is_shown);
    Test.add_func("/languages-settings/download-after-closing", test_a_download_is_followed_after_the_page_closes);
    Test.add_func("/languages-settings/disconnected", test_disconnecting_clears_the_languages);

    return Test.run();
}
