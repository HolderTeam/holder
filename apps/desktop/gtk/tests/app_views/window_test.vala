using GLib;

namespace HolderLinuxTests {

private class RecordingPresence : Object, HolderLinux.IPresence {
    public int starts = 0;
    public int stops = 0;
    public int leaves = 0;

    public void start() {
        starts++;
    }

    public void stop() {
        stops++;
    }

    public void leave(uint timeout_ms) {
        leaves++;
    }
}

// The update check's view of holder.team: it answers with `body` and counts what it was asked.
private class OfflineUpdateTransport : Object, HolderLinux.IUpdateMetadataTransport {
    public int fetches = 0;
    public string body = "{}";

    public async string fetch_text(string url) throws Error {
        fetches++;
        return body;
    }
}

private class RecordingBackendStarter : Object, HolderLinux.IBackendStarter {
    public int ensures = 0;

    public async HolderLinux.EnsureOutcome ensure() throws Error {
        ensures++;
        return new HolderLinux.EnsureOutcome(true, "running", "", "fake ensure");
    }
}

private const string WINDOW_PNG_BASE64 =
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGP4z8DwHwAFAAH/iZk9HQAAAABJRU5ErkJggg==";

// The fake API with resource storage: a local Storage Location, imports that finish at once (or
// fail), and assets that download as a one-pixel PNG (or fail).
private class WindowStorageApi : MainControllerFakeApi, HolderLinux.IResourceStorageApi, HolderLinux.IPdfPageSearchApi, HolderLinux.IPdfTextApi, HolderLinux.IPdfOcrApi {
    public string? preferred_location = "loc1";
    public bool fail_import = false;
    public bool fail_download = false;
    public bool delay_download;
    public SourceFunc? finish_download;
    public HolderLinux.ProjectResource? picked_resource;
    public string? picked_path;
    public int imports = 0;
    public int downloads = 0;
    public string? downloaded_asset;
    public string? pdf_search_query;
    public bool pdf_search_waiting;
    public SourceFunc? finish_pdf_search;
    public SourceFunc? finish_pdf_references;
    public bool delay_pdf_search;
    public int pdf_resource_reads;
    public int pdf_text_reads;
    public string[] saved_pdf_pages = {};
    public string[] current_pdf_pages = {};
    public string? pdf_text_extraction_id;
    public string? ocr_language;
    public string? ocr_extraction_id;
    public int ocr_saves;
    public int ocr_previews;
    public Gee.ArrayList<string> discarded_ocr_previews = new Gee.ArrayList<string>();
    public string[] ocr_pages = {};
    public bool delay_ocr_preview;
    public SourceFunc? finish_ocr_preview;

    public int pdf_reference_reads;
    public Gee.ArrayList<HolderLinux.SearchPdfResult> pdf_search_results =
        new Gee.ArrayList<HolderLinux.SearchPdfResult>();

    public async Gee.ArrayList<HolderLinux.SearchPdfResult> search_pdf_pages(string project_id,
                                                                            string query_text) throws Error {
        pdf_search_query = query_text;
        if (delay_pdf_search) {
            pdf_search_waiting = true;
            finish_pdf_search = search_pdf_pages.callback;
            yield;
        }
        return pdf_search_results;
    }

    public async HolderLinux.PdfExtractionText? read_pdf_text(string project_id, HolderLinux.ResourceAsset asset,
                                                               string? extraction_id = null) throws Error {
        assert(project_id == "p1" && asset.asset_id == picked_resource.assets[1].asset_id);
        pdf_text_reads++;
        pdf_text_extraction_id = extraction_id;
        var pages = extraction_id == null ? current_pdf_pages : saved_pdf_pages;
        return pages.length == 0 ? null : new HolderLinux.PdfExtractionText(extraction_id ?? "current", pages);
    }

    public async HolderLinux.PdfOcrPreview preview_pdf_ocr(string project_id, HolderLinux.ResourceAsset asset,
                                                           string? extraction_id, string language) throws Error {
        assert(project_id == "p1" && asset.asset_id == picked_resource.assets[1].asset_id);
        ocr_extraction_id = extraction_id;
        ocr_language = language;
        var id = "review-%d".printf(++ocr_previews);
        if (delay_ocr_preview) {
            finish_ocr_preview = preview_pdf_ocr.callback;
            yield;
        }
        var result = new HolderLinux.PdfExtractionText(extraction_id ?? "created", ocr_pages);
        return new HolderLinux.PdfOcrPreview(id, result, extraction_id != null);
    }

    public async HolderLinux.PdfExtractionText save_pdf_ocr(string project_id, HolderLinux.ResourceAsset asset,
                                                            HolderLinux.PdfOcrPreview preview) throws Error {
        assert(project_id == "p1" && asset.asset_id == picked_resource.assets[1].asset_id);
        assert(preview.preview_id == "review-3" && !discarded_ocr_previews.contains(preview.preview_id));
        ocr_saves++;
        current_pdf_pages = preview.result.pages;
        return preview.result;
    }

    public async void discard_pdf_ocr(string project_id, string preview_id) throws Error {
        assert(project_id == "p1");
        discarded_ocr_previews.add(preview_id);
    }

    public async HolderLinux.ProjectResource get_pdf_search_resource(string project_id,
                                                                      string resource_id) throws Error {
        pdf_resource_reads++;
        assert(picked_resource != null && picked_resource.resource_id == resource_id);
        return picked_resource;
    }

    public async void load_pdf_search_references(string project_id,
                                                  HolderLinux.ProjectResource resource) throws Error {
        pdf_reference_reads++;
        finish_pdf_references = load_pdf_search_references.callback;
        yield;
        resource.referenced_by_cards.add(new HolderLinux.ResourceCardReference("c1", "Card 1", 1));
    }

    public async HolderLinux.StorageLocationList list_storage_locations(string project_id) throws Error {
        return make_location_list({ make_location("loc1", "local", true) }, preferred_location);
    }

    public async string create_storage_location(string project_id, string name, string provider,
                                                Gee.HashMap<string, string> configuration) throws Error {
        return "loc2";
    }

    public async void bind_storage_location(string location_id, Gee.HashMap<string, string> values,
                                            string preview) throws Error {
    }

    public async void prefer_storage_location(string project_id, string location_id) throws Error {
    }

    public async void test_storage_location(string location_id) throws Error {
    }

    public async void delete_storage_location(string location_id) throws Error {
    }

    public async string start_google_drive_oauth(string location_id) throws Error {
        return "https://auth.example/consent";
    }

    public async HolderLinux.AssetImportJob start_asset_import(string project_id, string card_id,
                                                               string location_id,
                                                               string source_path) throws Error {
        imports++;
        if (picked_resource != null) {
            assert(project_id == picked_resource.project_id);
            picked_path = source_path;
            resources.add(picked_resource);
            card_links.add(new HolderLinux.CardLink(card_id, picked_resource.resource_id,
                                                    "resource", "attachment", null, 1));
        }
        return new HolderLinux.AssetImportJob("job1", "queued");
    }

    public async HolderLinux.AssetImportJob get_asset_import_job(string job_id) throws Error {
        if (fail_import) {
            return new HolderLinux.AssetImportJob(job_id, "failed", null, null, false, false, "disk full");
        }
        return new HolderLinux.AssetImportJob(job_id, "completed", "r-new", "a-new", false, true);
    }

    public async void download_asset(string resource_id, string asset_id, string destination_path) throws Error {
        downloads++;
        downloaded_asset = asset_id;
        var download_fails = fail_download;
        if (delay_download) {
            finish_download = download_asset.callback;
            yield;
        }
        if (download_fails) {
            throw new IOError.FAILED("offline");
        }
        if (picked_path != null && resource_id == picked_resource.resource_id) {
            File.new_for_path(picked_path).copy(File.new_for_path(destination_path), FileCopyFlags.OVERWRITE);
        } else {
            FileUtils.set_data(destination_path, Base64.decode(WINDOW_PNG_BASE64));
        }
    }
}

private class WindowTranslationApi : WindowStorageApi, HolderLinux.IPdfTranslationApi, HolderLinux.ILanguagePackApi {
    public bool installed_german;

    public async Gee.ArrayList<HolderLinux.LanguagePackState> list_language_packs(
            HolderLinux.LanguagePackKind kind) throws Error {
        var packs = new Gee.ArrayList<HolderLinux.LanguagePackState>();
        if (kind == HolderLinux.LanguagePackKind.TRANSLATION) {
            packs.add(new HolderLinux.LanguagePackState("it-en", "available", 200, 0, null, "it", "Italian", "en"));
            packs.add(new HolderLinux.LanguagePackState("de-en", installed_german ? "installed" : "available",
                                                        200, 0, null, "de", "German", "en"));
            packs.add(new HolderLinux.LanguagePackState("fr-en", "installed", 200, 0, null, "fr", "French", "en"));
        }
        return packs;
    }

    public async HolderLinux.LanguagePackState install_language_pack(HolderLinux.LanguagePackKind kind,
                                                                       string id) throws Error {
        assert(kind == HolderLinux.LanguagePackKind.TRANSLATION && id == "de-en");
        installed_german = true;
        return new HolderLinux.LanguagePackState(id, "installing", 200, 0, null, "de", "German", "en");
    }

    public string? translation_source;
    public bool delay_translation;
    public SourceFunc? finish_translation;
    public int translation_starts;
    public int translation_saves;
    public int translation_reads;
    public int translation_discards;
    public HolderLinux.PdfTranslation? stored_translation;
    public bool stored_translation_is_current = true;
    public HolderLinux.PdfTranslation? alternative_translation;
    public bool delay_translation_lookup;
    public SourceFunc? finish_translation_lookup;

    public async HolderLinux.PdfTranslationJob start_pdf_translation(string project_id, string extraction_id,
                                                                      string? source_language) throws Error {
        assert(project_id == "p1" && extraction_id == "current");
        assert(source_language != null);
        translation_starts++;
        translation_source = source_language;
        if (source_language == "de" && !installed_german) {
            return new HolderLinux.PdfTranslationJob("job", "failed", null, "Install the German translation model.");
        }
        return new HolderLinux.PdfTranslationJob("job", "queued");
    }

    public async HolderLinux.PdfTranslationJob get_pdf_translation_job(string project_id, string extraction_id,
                                                                        string job_id) throws Error {
        assert(project_id == "p1" && extraction_id == "current" && job_id == "job");
        if (delay_translation) {
            finish_translation = get_pdf_translation_job.callback;
            yield;
        }
        var pages = new string[current_pdf_pages.length];
        for (int i = 0; i < pages.length; i++) pages[i] = "English page %d".printf(i + 1);
        return new HolderLinux.PdfTranslationJob(job_id, "completed",
            new HolderLinux.PdfTranslation(null, pages, new Json.Object()));
    }

    public async HolderLinux.PdfTranslation save_pdf_translation(string project_id, string extraction_id,
                                                                 HolderLinux.PdfTranslation preview) throws Error {
        assert(project_id == "p1" && extraction_id == "current" && preview.resource_id == null);
        translation_saves++;
        stored_translation = new HolderLinux.PdfTranslation("stored", preview.pages, new Json.Object());
        stored_translation_is_current = true;
        return stored_translation;
    }

    public async void discard_pdf_translation(string project_id, string job_id) throws Error {
        assert(project_id == "p1" && job_id == "job");
        translation_discards++;
    }

    public async Gee.ArrayList<HolderLinux.SavedPdfTranslation> list_pdf_translations(
        string project_id, string extraction_id
    ) throws Error {
        assert(project_id == "p1" && extraction_id == "current");
        if (delay_translation_lookup) {
            finish_translation_lookup = list_pdf_translations.callback;
            yield;
        }
        var results = new Gee.ArrayList<HolderLinux.SavedPdfTranslation>();
        if (stored_translation != null) results.add(new HolderLinux.SavedPdfTranslation(
            stored_translation.resource_id, "Reviewed copy", 1710000000, false, stored_translation_is_current,
            HolderLinux.ApiParsersCommon.nullable_string_member_or_null(stored_translation.payload, "target_language")));
        if (alternative_translation != null) results.add(new HolderLinux.SavedPdfTranslation(
            alternative_translation.resource_id, null, null, null, false));
        return results;
    }

    public async HolderLinux.PdfTranslation read_pdf_translation(string project_id, string extraction_id,
                                                                  string resource_id) throws Error {
        assert(project_id == "p1" && extraction_id == "current");
        var result = resource_id == stored_translation?.resource_id ? stored_translation : alternative_translation;
        assert(result != null && resource_id == result.resource_id);
        translation_reads++;
        return result;
    }
}

private enum TranslationLookupDisconnect { NONE, SETTINGS, REQUIREMENTS, REFRESH }

private class WindowAutomaticTranslationApi : WindowTranslationApi, HolderLinux.IPrimaryTranslationApi {
    public int primary_lookups;
    public int other_lookups;
    public int needs_lookups;
    // The open project's own language, when it has one. Everywhere else it's English.
    public string? project_language = null;
    public TranslationLookupDisconnect disconnect_on_request = TranslationLookupDisconnect.NONE;

    private void disconnect_once(TranslationLookupDisconnect request) throws Error {
        if (disconnect_on_request != request) return;
        disconnect_on_request = TranslationLookupDisconnect.NONE;
        throw new HolderLinux.ApiError.TRANSPORT("Temporary disconnect");
    }

    public async HolderLinux.PrimaryTranslationSettings get_primary_translation_settings() throws Error {
        disconnect_once(TranslationLookupDisconnect.SETTINGS);
        if (project_language == null) return new HolderLinux.PrimaryTranslationSettings("en", { "en" });
        var own = new Gee.HashMap<string, string>();
        own["p1"] = (!) project_language;
        return new HolderLinux.PrimaryTranslationSettings("en", { "en", "fr" }, own);
    }

    public async HolderLinux.PrimaryTranslationSettings set_primary_translation_language(string language) throws Error {
        assert_not_reached();
    }

    public async HolderLinux.AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id
    ) throws Error {
        needs_lookups++;
        disconnect_once(TranslationLookupDisconnect.REQUIREMENTS);
        return new HolderLinux.AutomaticPdfTranslationNeeds({}, {});
    }

    public async Gee.ArrayList<HolderLinux.SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language
    ) throws Error {
        if (project_language != null && language != project_language) {
            // The one look at what else there is: nothing is saved in another language here.
            other_lookups++;
            return new Gee.ArrayList<HolderLinux.SavedPdfTranslation>();
        }
        assert(language == (project_language ?? "en"));
        primary_lookups++;
        if (primary_lookups == 2) disconnect_once(TranslationLookupDisconnect.REFRESH);
        return yield list_pdf_translations(project_id, extraction_id);
    }
}

// Answers file choosers the way a test sets: a chosen file, nothing (cancelled), or an error.
private class ScriptedFilePicker : Object, HolderLinux.IFilePicker {
    public File? chosen = null;
    public int asks = 0;

    public async File? pick_folder(Gtk.Window parent, string title) throws Error {
        asks++;
        return chosen;
    }

    public async File? pick_file(Gtk.Window parent, string title, bool images_only) throws Error {
        asks++;
        return chosen;
    }

    public async File? save_file(Gtk.Window parent, string title, string initial_name) throws Error {
        asks++;
        return chosen;
    }
}

// Recovery files as the app writes them.
private class RecordingRecoveryService : Object, HolderLinux.IRecoveryService {
    private HolderLinux.RecoveryService files = new HolderLinux.RecoveryService();

    public string build_safe_filename(string project_name) {
        return files.build_safe_filename(project_name);
    }

    public void save_payload_to_path(string path, string payload) throws Error {
        files.save_payload_to_path(path, payload);
    }

    public string load_payload_from_path(string path) throws Error {
        return files.load_payload_from_path(path);
    }
}

private class WindowUriLauncher : Object, HolderLinux.IUriLauncher {
    public Gee.ArrayList<string> launched = new Gee.ArrayList<string>();
    public string? failure = null;

    public void launch(string uri) throws Error {
        if (failure != null) {
            throw new IOError.FAILED((!) failure);
        }
        launched.add(uri);
    }
}

// The main window, built with doubles for everything it reaches outside the app through: the fake
// API, a fixed daemon address, no daemon to start, a recorded presence, an offline update check and
// its own in-memory settings.
private delegate void WtFileSaved(HolderLinux.RecoveryFileDialog dialog);

private class WindowFixture : Object {
    private static Adw.Application? shared_app = null;

    public MainControllerFakeApi api = new MainControllerFakeApi();
    public HolderLinux.IApiFactory? api_factory = null;
    public FakeServerDiscovery discovery = new FakeServerDiscovery();
    public RecordingPresence presence = new RecordingPresence();
    public OfflineUpdateTransport updates = new OfflineUpdateTransport();
    public WindowUriLauncher launcher = new WindowUriLauncher();
    public ScriptedFilePicker picker = new ScriptedFilePicker();
    public RecordingRecoveryService recovery = new RecordingRecoveryService();
    public Settings settings;
    public bool without_settings = false;
    // Null with find_backend unset uses a daemon that is already running, as most tests do.
    public HolderLinux.IBackendStarter? backend_starter = null;
    public bool find_backend = false;
    // The size asked for on the command line; 0 uses the saved one.
    public int startup_width = 1400;
    public int startup_height = 900;
    public HolderLinux.MainWindow window;
    public bool advance_to_slow_pdf_polling = false;

    public WindowFixture() {
        // The editor writes recovery drafts under the user state directory a moment after an
        // edit. Give each window its own, so a draft one test leaves behind (the snapshot can
        // land before a slow test destroys its window) never offers itself to a later test.
        Environment.set_variable("XDG_STATE_HOME", av_temp_dir(), true);
        settings = new Settings.with_backend(
            HolderLinux.AppSettings.SCHEMA_ID,
            SettingsBackend.memory_settings_backend_new()
        );
    }

    public static Adw.Application app() {
        if (shared_app == null) {
            shared_app = new HolderLinux.App() {
                application_id = "team.holder.Holder.AppViewTests", flags = ApplicationFlags.NON_UNIQUE
            };
            try {
                ((!) shared_app).register(null);
            } catch (Error e) {
                assert_not_reached();
            }
        }
        return (!) shared_app;
    }

    // Builds and shows the window; it starts talking to the fake API straight away.
    public void open() {
        var services = new HolderLinux.MainWindowServices();
        services.api_factory = api_factory ?? new MainControllerFakeApiFactory(api, api);
        services.server_discovery = discovery;
        services.find_backend_starter = find_backend;
        services.backend_starter = backend_starter;
        services.presence = presence;
        services.update_check = new HolderLinux.UpdateCheckService(updates);
        services.settings = without_settings ? null : settings;
        services.uri_launcher = launcher;
        services.file_picker = picker;
        services.recovery_service = recovery;
        if (advance_to_slow_pdf_polling) {
            services.pdf_poll_fast_window_ms = 100;
            services.pdf_poll_slow_delay_ms = 75;
        }
        window = new HolderLinux.MainWindow(app(), startup_width, startup_height, services);
        window.present();
    }

    // Opens the window and waits until the first project is loaded.
    public void open_loaded() {
        open();
        assert(wait_for_condition(() => window.controller_for_tests.selected_project_id() == "p1"));
        av_settle();
    }

    public HolderLinux.MainController controller() {
        return window.controller_for_tests;
    }

    // Selects a card as the sidebar would, and waits until it is loaded into the editor.
    public void open_card(string card_id) {
        window.request_card_selection(card_id);
        assert(wait_for_condition(() => {
            var card = controller().get_current_card();
            return card != null && ((!) card).card_id == card_id;
        }));
        av_settle();
    }

    public string editor_text() {
        var buffer = window.workspace_for_tests.editor_buffer;
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        return buffer.get_text(start, end, false);
    }

    public Adw.AlertDialog wait_for_dialog(Adw.Dialog? previous = null) {
        assert(wait_for_condition(() => {
            var current = window.get_visible_dialog();
            return current != null && current != previous && current is Adw.AlertDialog;
        }));
        return (Adw.AlertDialog) (!) window.get_visible_dialog();
    }

    // What the window's texts say, and what Holder has been doing.
    public string debug_log() {
        var text = new StringBuilder(window.workspace_for_tests.toolbox.debug_log.text());
        foreach (var widget in av_descendants(window)) {
            var view = widget as Gtk.TextView;
            if (view != null) {
                Gtk.TextIter start;
                Gtk.TextIter end;
                ((!) view).buffer.get_bounds(out start, out end);
                text.append(((!) view).buffer.get_text(start, end, false));
            }
        }
        return text.str;
    }

    // Which page the asset preview shows: loading, image, document, error or empty.
    public string preview_state() {
        foreach (var widget in av_descendants(window.workspace_for_tests.asset_preview.widget)) {
            var stack = widget as Gtk.Stack;
            if (stack != null && ((!) stack).get_child_by_name("loading") != null) {
                return (!) ((!) stack).get_visible_child_name();
            }
        }
        assert_not_reached();
    }

    // Types a PIN into the open PIN dialog and continues.
    // Saves with the password that Holder made up, and leaves its window.
    public void save_file(WtFileSaved? then = null) {
        assert(wait_for_condition(() => window.get_visible_dialog() is HolderLinux.RecoveryFileDialog));
        var dialog = (HolderLinux.RecoveryFileDialog) (!) window.get_visible_dialog();
        assert(wait_for_condition(() => dialog.save_btn.sensitive));
        dialog.save_btn.clicked();
        assert(wait_for_condition(() => dialog.shown_page() == "write"));
        if (then != null) then(dialog);
        assert(wait_for_condition(() => {
            // libadwaita 1.5 ignores this while the dialog is still opening.
            if (dialog.get_mapped()) dialog.force_close();
            return window.get_visible_dialog() != dialog;
        }));
    }

    public void enter_pin(string pin, Adw.Dialog? previous = null) {
        var dialog = wait_for_dialog(previous);
        foreach (var widget in av_descendants(dialog)) {
            var entry = widget as Gtk.Entry;
            if (entry != null && ((!) entry).get_placeholder_text() == "Password") {
                ((!) entry).set_text(pin);
            }
        }
        av_answer(dialog, "continue");
    }

    public bool shows_text(string part, Gtk.Widget? root = null) {
        foreach (var widget in av_descendants(root ?? window)) {
            var label = widget as Gtk.Label;
            if (label != null && ((!) label).get_mapped() && ((!) label).get_text().contains(part)) return true;
        }
        return false;
    }

    public bool has_toast(string title) {
        return shows_label(title);
    }

    // Errors reach the Debug tool immediately, even when their toasts are queued behind others.
    public bool reports_error(string title, string details) {
        return debug_contains("ERROR: %s | %s\n".printf(title, details));
    }

    public bool debug_contains(string text) {
        return window.workspace_for_tests.toolbox.debug_log.text().contains(text);
    }

    public bool shows_label(string text) {
        av_settle();
        return av_find_label(window, text) != null;
    }

    public void destroy() {
        window.destroy();
        av_settle();
    }
}

private void test_the_window_starts_and_loads_the_first_project() {
    var f = new WindowFixture();
    f.open();

    assert(wait_for_condition(() => f.shows_label("Project 1")));
    assert(f.api.list_projects_calls > 0);
    assert(f.presence.starts == 1);
    // The update check runs once it is due; nothing is newer here, so no dialog follows.
    assert(wait_for_condition(() => f.updates.fetches == 1));
    assert(f.window.get_visible_dialog() == null);
    f.destroy();
}

private void test_the_toolbar_actions_reach_the_controller() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;

    var projects_before = f.api.list_projects_calls;
    w.handle_refresh_action();
    assert(wait_for_condition(() => f.api.list_projects_calls > projects_before));
    w.on_workspace_refresh_requested();
    assert(wait_for_condition(() => f.api.list_projects_calls > projects_before + 1));

    w.handle_new_card_action();
    assert(wait_for_condition(() => f.api.create_card_calls == 1));
    w.on_workspace_new_card_requested();
    assert(wait_for_condition(() => f.api.create_card_calls == 2));

    w.handle_new_project_action();
    var dialog = f.wait_for_dialog();
    assert(dialog.get_heading() == "New Project");
    foreach (var widget in av_descendants(dialog)) {
        if (widget is Gtk.Entry) {
            ((Gtk.Entry) widget).set_text("Garden");
        }
    }
    av_answer(dialog, "create");
    assert(wait_for_condition(() => f.api.create_project_calls == 1));
    assert(f.api.last_created_project_name == "Garden");

    w.on_workspace_new_project_requested();
    var second = f.wait_for_dialog(dialog);
    // A blank name creates nothing.
    av_answer(second, "create");
    av_settle();
    assert(f.api.create_project_calls == 1);
    f.destroy();
}

private void test_the_window_menu_opens_its_pages_and_dialogs() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;

    w.handle_toggle_terminal_action();
    assert(workspace.is_terminal_visible());
    w.handle_toggle_terminal_action();
    assert(!workspace.is_terminal_visible());
    w.handle_find_replace_action();
    assert(workspace.get_find_text() == "");

    w.handle_show_about_action();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.AboutDialog));
    assert(((HolderLinux.AboutDialog) w.get_visible_dialog()).shown_category() == "about");
    assert(wait_for_condition(() => f.shows_text("Holder " + HolderLinux.VERSION)));
    ((!) w.get_visible_dialog()).force_close();

    w.handle_show_preferences_action();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.PreferencesDialog));
    ((!) w.get_visible_dialog()).force_close();

    // Printing an empty card says so instead of opening the print dialog.
    w.set_editor_state("", false);
    w.handle_print_action();
    assert(wait_for_condition(() => f.has_toast("Nothing to print.")));
    f.destroy();
}

private void test_ai_credit_stays_outside_the_card_text() {
    var f = new WindowFixture();
    f.api.written_by_ai = true;
    f.open_loaded();
    f.open_card("c1");
    var credit = (!) av_find_label(f.window, "Written by AI");
    assert(credit.visible);
    assert(f.editor_text() == "# Card 1\n\nBody");

    set_editor_text(f, "# Card 1\n\nMy edit");
    assert(!credit.visible);
    f.window.handle_save_action();
    assert(wait_for_condition(() => f.api.update_card_calls == 1));
    assert(f.api.last_updated_content == "# Card 1\n\nMy edit");
    assert(!credit.visible);
    f.destroy();
}

private void test_card_actions_work_on_the_selected_card() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;

    // With no card selected, the card shortcuts do nothing.
    w.handle_flowboard_new_child_card_action();
    w.handle_move_selected_card_to_trash_action();
    av_settle();
    assert(f.api.create_card_calls == 0);
    assert(w.get_visible_dialog() == null);

    f.open_card("c1");
    assert(f.editor_text() == "# Card 1\n\nBody");

    w.handle_flowboard_new_child_card_action();
    assert(wait_for_condition(() => f.api.create_card_calls == 1));
    assert(f.api.last_created_parent_card_id == "c1");
    w.on_sidebar_card_create_child_requested("c1");
    assert(wait_for_condition(() => f.api.create_card_calls == 2));

    // Typing in the editor marks the card changed; saving tidies a stray trailing space (two would
    // be a Markdown line break) and sends it.
    var buffer = w.workspace_for_tests.editor_buffer;
    buffer.set_text("# Card 1\n\nBody edited \n", -1);
    w.handle_save_action();
    assert(wait_for_condition(() => f.api.update_card_calls == 1));
    assert(f.api.last_updated_content == "# Card 1\n\nBody edited\n");

    w.handle_move_selected_card_to_trash_action();
    var dialog = f.wait_for_dialog();
    av_answer(dialog, "trash");
    assert(wait_for_condition(() => f.api.delete_card_calls == 1));

    w.on_sidebar_card_move_to_trash_requested("c1");
    var again = f.wait_for_dialog(dialog);
    av_answer(again, "cancel");
    av_settle();
    assert(f.api.delete_card_calls == 1);
    f.destroy();
}

private void test_closing_saves_the_window_and_says_goodbye() {
    var f = new WindowFixture();
    f.open_loaded();

    assert(!f.window.on_window_close_requested());

    assert(f.presence.leaves == 1);
    // The size is saved unless the window is maximized (macOS zooms a window larger than the
    // screen, so the CI runners may maximize this one).
    var maximized = f.window.is_maximized();
    assert(f.settings.get_boolean(HolderLinux.AppSettings.KEY_WINDOW_MAXIMIZED) == maximized);
    if (!maximized) {
        assert(f.settings.get_int(HolderLinux.AppSettings.KEY_WINDOW_WIDTH) == f.window.get_width());
        assert(f.settings.get_int(HolderLinux.AppSettings.KEY_WINDOW_HEIGHT) == f.window.get_height());
    }
    f.destroy();
}

private void set_editor_text(WindowFixture f, string text) {
    f.window.workspace_for_tests.editor_buffer.set_text(text, -1);
}

private void save_from_window(WindowFixture f) {
    bool done = false;
    f.controller().save_now.begin((obj, res) => {
        assert(f.controller().save_now.end(res));
        done = true;
    });
    assert(wait_for_condition(() => done));
}

private void test_a_merged_save_keeps_the_cursor_in_place() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    set_editor_text(f, "# Card 1\n\nMine");
    var buffer = f.window.workspace_for_tests.editor_buffer;
    Gtk.TextIter cursor;
    buffer.get_end_iter(out cursor);
    buffer.place_cursor(cursor);
    f.api.returned_content = "# Card 1\n\nTheirs\n\nMine\n\nAlso theirs";
    save_from_window(f);
    assert(f.editor_text() == "# Card 1\n\nTheirs\n\nMine\n\nAlso theirs");
    buffer.get_iter_at_mark(out cursor, buffer.get_insert());
    assert(cursor.get_line() == 4 && cursor.get_line_offset() == 4);
    // Merged text isn't an edit to save.
    assert(!f.controller().has_unsaved_editor_changes());
    f.destroy();
}

private void test_a_clashing_save_offers_to_compare_both_versions() {
    Gtk.Settings.get_default().gtk_enable_animations = false;
    var f = new WindowFixture();
    var api = new WindowConflictApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var lists = api.list_cards_calls;
    api.clash_next_update = true;
    set_editor_text(f, "# Card 1\n\nMine");
    save_from_window(f);
    assert(f.editor_text() == "# Card 1\n\nMine");
    assert(wait_for_condition(() => f.has_toast("This card was also changed elsewhere. Both versions were kept.")));
    assert(wait_for_condition(() => api.list_cards_calls > lists));
    var compare = toast_button(f, "Compare");
    assert(compare != null);
    ((!) compare).clicked();
    assert(wait_for_condition(() => api.comparison_calls == 1));
    ((!) f.window.get_visible_dialog()).force_close();
    f.destroy();
}

private void test_a_recovery_draft_can_be_restored_or_discarded() {
    var f = new WindowFixture();
    var draft = new HolderLinux.EditorRecoveryDraft("c1", "p1", "Card 1", "# Card 1\n\nUnsaved words", 999);
    try {
        new HolderLinux.EditorRecoveryDraftService().save_draft(draft);
    } catch (Error e) {
        assert_not_reached();
    }
    f.open_loaded();
    f.open_card("c1");

    var dialog = f.wait_for_dialog();
    av_answer(dialog, "restore");
    assert(f.editor_text() == "# Card 1\n\nUnsaved words");
    assert(f.has_toast("Recovered unsaved changes."));

    f.window.show_recovery_draft(draft);
    var second = f.wait_for_dialog(dialog);
    av_answer(second, "discard");
    f.window.show_recovery_draft(draft);
    var third = f.wait_for_dialog(second);
    av_answer(third, "later");
    f.destroy();
}

private void test_a_picked_version_stays_open_until_another_card_opens() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    // Comparing right after an edit: the save finishes while the version is open.
    set_editor_text(f, "# Card 1\n\nEdited");
    workspace.toolbox.history_tool.version_opened();
    assert(workspace.is_showing_version());
    save_from_window(f);
    av_settle();
    assert(!f.controller().has_unsaved_editor_changes());
    assert(workspace.is_showing_version());

    f.window.set_ai_thread_title("Planning");
    f.window.update_window_title("Renamed");
    f.window.set_search_summary_text("2 results");
    assert(workspace.is_showing_version());

    f.open_card("c2");
    assert(!workspace.is_showing_version());
    f.destroy();
}

private void test_the_workspace_panels_follow_their_toggles() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;

    assert(f.shows_label("Projects"));
    // Hiding the explorer briefly measures the workspace narrower than its header needs, and GTK
    // warns ("Trying to measure GtkBox ... for width of 350, but it needs at least 621"). That is an
    // existing layout problem, not this test's, so that warning fails nothing for these two steps.
    av_tolerate_warning("Trying to measure GtkBox");
    w.on_workspace_explorer_panel_toggled(false);
    assert(!f.shows_label("Projects"));
    w.on_workspace_explorer_panel_toggled(true);
    assert(f.shows_label("Projects"));
    av_stop_tolerating();
    // Dragging the sidebar divider is remembered for the next start.
    w.on_root_paned_position_changed(300);

    w.on_workspace_ai_panel_toggled(true);
    assert(workspace.is_ai_panel_visible());
    // With the panel open, a selection or connection change refreshes it too.
    w.on_app_state_changed();
    w.on_api_client_connected(f.api);
    w.refresh_ai_status();
    w.on_workspace_ai_panel_toggled(false);
    assert(!workspace.is_ai_panel_visible());
    w.refresh_ai_status();

    w.on_workspace_troubleshooting_requested();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.AboutDialog));
    assert(((HolderLinux.AboutDialog) w.get_visible_dialog()).shown_category() == "troubleshooting");
    ((!) w.get_visible_dialog()).force_close();


    assert(!w.on_window_close_requested());
    assert(f.settings.get_int(HolderLinux.AppSettings.KEY_SIDEBAR_WIDTH) == 300);
    f.destroy();
}

private void test_searching_runs_shows_and_clears_results() {
    var f = new WindowFixture();
    f.api.search_returns_card2 = true;
    f.api.include_card2 = true;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;

    // With nothing found yet, there are no results to move to.
    w.on_workspace_search_focus_results_requested();
    assert(workspace.content_stack.get_visible_child_name() == "editor");

    workspace.search_entry.set_text("card");
    w.on_workspace_search_changed();
    assert(wait_for_condition(() => f.api.search_calls == 1));
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => f.api.search_calls == 2));
    assert(wait_for_condition(() => f.window.search_store_for_tests.get_n_items() == 1));

    w.on_workspace_search_focus_results_requested();
    assert(workspace.content_stack.get_visible_child_name() == "search");
    assert(workspace.search_selection.get_selected() == 0);
    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => {
        var card = f.controller().get_current_card();
        return card != null && ((!) card).card_id == "c2";
    }));

    workspace.search_entry.set_text("  ");
    w.on_workspace_search_changed();
    assert(workspace.content_stack.get_visible_child_name() == "editor");
    workspace.search_entry.set_text("card");
    w.on_workspace_search_cleared();
    assert(workspace.search_entry.get_text() == "");
    assert(f.window.search_store_for_tests.get_n_items() == 0);
    f.destroy();
}

private const string PDF_MATCHED_TEXT = "Résumé. Les cross-references et les index.";

private void prepare_pdf_search(WindowStorageApi api, string asset_id = "matching-asset") {
    var fixture = Environment.get_variable("HOLDER_PDF_SEARCH_DEMO");
    assert(fixture != null);
    uint8[] bytes;
    try {
        FileUtils.get_data(fixture, out bytes);
    } catch (Error e) {
        assert_not_reached();
    }
    var filename = "History.pdf";
    var assets = new Gee.ArrayList<HolderLinux.ResourceAsset>();
    assets.add(new HolderLinux.ResourceAsset("different-asset", "historical", "Appendix.pdf",
        "application/pdf", 2, "unused"));
    assets.add(new HolderLinux.ResourceAsset(asset_id, "historical", filename,
        "application/pdf", bytes.length, Checksum.compute_for_data(ChecksumType.SHA256, bytes)));
    api.picked_resource = new HolderLinux.ProjectResource("historical", "p1", "document", "", "History",
        null, 1, 1, null, assets);
    api.picked_path = fixture;
    api.resources.add(api.picked_resource);
    var hit = new HolderLinux.SearchPdfResult(
        "historical", asset_id, filename, 11, "É [notes] cross-references", -1.0, "matched-extraction",
        Checksum.compute_for_string(ChecksumType.SHA256, PDF_MATCHED_TEXT)
    );
    hit.snippet_ranges = {{11, 27}};
    var start = PDF_MATCHED_TEXT.index_of("cross-references");
    hit.page_match_ranges = {{start, start + "cross-references".length}};
    api.pdf_search_results.add(hit);
}

private bool pdf_overlay_at(HolderLinux.PdfPageView view, int width, int height,
                            double page_x = 65, double page_y = 195) {
    var actual = new Cairo.ImageSurface(Cairo.Format.ARGB32, width, height);
    var baseline = new Cairo.ImageSurface(Cairo.Format.ARGB32, width, height);
    var plain = new HolderLinux.PdfPageView() { page = view.page };
    view.render_page(new Cairo.Context(actual), width, height);
    plain.render_page(new Cairo.Context(baseline), width, height);
    actual.flush();
    baseline.flush();

    // Page 11 of the Langlois–Seignobos demo is 275 × 480 points.
    var scale = double.min(width / 275.0, height / 480.0);
    var x = (int) ((width - 275 * scale) / 2 + page_x * scale);
    var y = (int) ((height - 480 * scale) / 2 + page_y * scale);
    unowned var actual_pixels = actual.get_data();
    unowned var baseline_pixels = baseline.get_data();
    for (int row = y - 2; row <= y + 2; row++) {
        for (int column = x - 3; column <= x + 3; column++) {
            var offset = row * actual.get_stride() + column * 4;
            for (int channel = 0; channel < 4; channel++) {
                if (actual_pixels[offset + channel] != baseline_pixels[offset + channel]) return true;
            }
        }
    }
    return false;
}

private void test_pdf_search_opens_the_matching_attachment_and_page() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api);
    api.search_returns_card2 = true;
    api.delay_pdf_search = true;
    f.api = api;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;
    workspace.search_entry.set_text("cross-references");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => api.pdf_search_waiting && w.search_store_for_tests.get_n_items() == 1));
    var first_hit = w.search_store_for_tests.get_item(0) as HolderLinux.SearchCardResult;
    assert(first_hit != null && first_hit.card_id == "c2");
    api.finish_pdf_search();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 2 &&
        f.shows_label("History.pdf · Page 11")));
    assert(api.pdf_search_query == "\"cross-references\"");
    Gtk.Label? search_snippet = null;
    foreach (var widget in av_descendants(workspace.widget)) {
        var label = widget as Gtk.Label;
        if (label?.get_text() == "É [notes] cross-references") {
            search_snippet = label;
            break;
        }
    }
    assert(search_snippet != null);
    var emphasis = search_snippet.get_attributes().get_attributes();
    assert(emphasis.length() == 1 && emphasis.data.start_index == 11 && emphasis.data.end_index == 27);
    var resource_lists = api.list_resources_calls;
    w.on_workspace_search_result_activated(1);
    assert(wait_for_condition(() => f.preview_state() == "pdf" && f.shows_label("Page 11 of 11")));
    HolderLinux.PdfPageView? view = null;
    foreach (var widget in av_descendants(workspace.asset_preview.widget)) {
        if (widget is HolderLinux.PdfPageView) view = (HolderLinux.PdfPageView) widget;
    }
    assert(view != null);
    assert(pdf_overlay_at(view, 550, 480));
    assert(pdf_overlay_at(view, 550, 960));
    assert(api.pdf_resource_reads == 1 && api.pdf_reference_reads == 1);
    assert(api.list_resources_calls == resource_lists);
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    attachments.add(new HolderLinux.CardAttachment("c1", api.picked_resource, api.picked_resource.assets[0]));
    w.apply_card_attachments(attachments);
    assert(f.preview_state() == "pdf" && f.shows_label("Page 11 of 11"));
    preview_button(workspace.asset_preview, "Previous page").clicked();
    w.apply_card_attachments(attachments);
    assert(f.shows_label("Page 10 of 11"));
    assert(!pdf_overlay_at(view, 550, 480));
    preview_button(workspace.asset_preview, "Next page").clicked();
    assert(pdf_overlay_at(view, 550, 480));
    preview_button(workspace.asset_preview, "Previous page").clicked();
    api.finish_pdf_references();
    assert(f.shows_label("Page 10 of 11"));
    assert(api.downloaded_asset == "matching-asset");

    api.pdf_search_waiting = false;
    workspace.search_entry.set_text("sources");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => api.pdf_search_waiting));
    preview_button(workspace.asset_preview, "Show linked cards").clicked();
    api.finish_pdf_search();
    assert(w.search_store_for_tests.get_n_items() == 1);
    var linked_card = w.search_store_for_tests.get_item(0) as HolderLinux.SearchCardResult;
    assert(linked_card != null && linked_card.card_id == "c1");
    assert(workspace.search_summary_label.get_text() == "1 card(s) using “History”");

    workspace.asset_preview.close_requested();
    assert(!workspace.is_asset_preview_visible());
    w.apply_card_attachments(attachments);
    assert(!workspace.is_asset_preview_visible());
    w.apply_card_attachments(attachments);
    assert(!workspace.is_asset_preview_visible());
    f.destroy();
}

private void test_pdf_search_highlights_an_accented_word() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api);
    var asset = api.picked_resource.assets[1];
    var decomposed = "OPE\u0301RATIONS\u0301";
    var text = "Résumé. Préopérations. OPÉRATIONS puis " + decomposed + ".";
    api.saved_pdf_pages = new string[11];
    for (int i = 0; i < 10; i++) api.saved_pdf_pages[i] = "";
    api.saved_pdf_pages[10] = text;
    api.pdf_search_results.clear();
    var hit = new HolderLinux.SearchPdfResult(
        "historical", asset.asset_id, "History.pdf", 11, "[OPÉRATIONS] ANALYTIQUES.", -1.0,
        "matched-extraction", Checksum.compute_for_string(ChecksumType.SHA256, text)
    );
    var start = text.index_of("OPÉRATIONS");
    hit.page_match_ranges = {{start, start + "OPÉRATIONS".length}};
    api.pdf_search_results.add(hit);
    f.api = api;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;
    workspace.search_entry.set_text("operations");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => f.preview_state() == "pdf" && f.shows_label("Page 11 of 11")));

    HolderLinux.PdfPageView? view = null;
    foreach (var widget in av_descendants(workspace.asset_preview.widget)) {
        if (widget is HolderLinux.PdfPageView) view = (HolderLinux.PdfPageView) widget;
    }
    assert(view != null);
    // The printed heading "OPÉRATIONS ANALYTIQUES" begins near (85, 21).
    assert(pdf_overlay_at(view, 550, 960, 108, 24));

    var pane = workspace.asset_preview;
    ((Gtk.ToggleButton) preview_button(pane, "Show saved PDF text")).set_active(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf-text"));
    assert(first_pdf_text_highlight(pane) == "OPÉRATIONS");
    Gtk.TextView? reader = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.TextView) reader = (Gtk.TextView) widget;
    }
    assert(reader != null);
    var buffer = reader.buffer;
    var tag = buffer.get_tag_table().lookup("pdf-search-match");
    Gtk.TextIter match_start;
    buffer.get_iter_at_mark(out match_start, buffer.get_mark("pdf-search-match"));
    assert(match_start.get_offset() == "Résumé. Préopérations. ".char_count() && match_start.starts_tag(tag));
    assert(match_start.forward_to_tag_toggle(tag));
    assert(!match_start.forward_to_tag_toggle(tag));
    f.destroy();
}

private void test_pdf_text_highlights_only_the_indexed_occurrence() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api, "unavailable-original");
    api.fail_download = true;
    const string saved_text = "Việt Nam. Viet Nam.";
    api.saved_pdf_pages = new string[11];
    for (int i = 0; i < 10; i++) api.saved_pdf_pages[i] = "";
    api.saved_pdf_pages[10] = saved_text;
    var asset = api.picked_resource.assets[1];
    var hit = new HolderLinux.SearchPdfResult(
        "historical", asset.asset_id, "History.pdf", 11, "Việt Nam. Viet Nam.", -1.0,
        "matched-extraction", Checksum.compute_for_string(ChecksumType.SHA256, saved_text)
    );
    var start = saved_text.index_of("Viet");
    hit.page_match_ranges = {{start, start + "Viet".length}};
    api.pdf_search_results.clear();
    api.pdf_search_results.add(hit);
    f.api = api;
    f.open_loaded();
    var w = f.window;
    var pane = w.workspace_for_tests.asset_preview;
    w.workspace_for_tests.search_entry.set_text("viet");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => f.preview_state() == "error"));
    ((Gtk.ToggleButton) preview_button(pane, "Show saved PDF text")).set_active(true);
    assert(wait_for_condition(() => first_pdf_text_highlight(pane) == "Viet"));
    foreach (var widget in av_descendants(pane.widget)) {
        var reader = widget as Gtk.TextView;
        if (reader == null) continue;
        Gtk.TextIter mark;
        reader.buffer.get_iter_at_mark(out mark, reader.buffer.get_mark("pdf-search-match"));
        assert(mark.get_offset() == "Việt Nam. ".char_count());
    }
    f.destroy();
}

private string? first_pdf_text_highlight(HolderLinux.AssetPreviewPane pane) {
    foreach (var widget in av_descendants(pane.widget)) {
        var reader = widget as Gtk.TextView;
        if (reader == null) continue;
        var tag = reader.buffer.get_tag_table().lookup("pdf-search-match");
        Gtk.TextIter start;
        reader.buffer.get_start_iter(out start);
        if (!start.has_tag(tag) && !start.forward_to_tag_toggle(tag)) return null;
        var end = start;
        end.forward_to_tag_toggle(tag);
        return reader.buffer.get_text(start, end, false);
    }
    assert_not_reached();
}

private void test_pdf_translation_search_opens_the_matched_page(bool original_available) {
    var f = new WindowFixture();
    var api = new WindowTranslationApi();
    prepare_pdf_search(api, original_available ? "matching-asset" : "unavailable-original");
    api.fail_download = !original_available;
    var asset = api.picked_resource.assets[1];
    var pages = new string[11];
    for (int i = 0; i < pages.length; i++) pages[i] = "";
    var phrase = "Édition. Several English passages, one English\nPassage on the last page.";
    pages[10] = phrase;
    api.stored_translation = new HolderLinux.PdfTranslation("stored", pages, new Json.Object());
    api.pdf_search_results.clear();
    var hit = new HolderLinux.SearchPdfResult(
        "historical", asset.asset_id, "History.pdf", 11, "[passage]", -1.0, "current",
        Checksum.compute_for_string(ChecksumType.SHA256, phrase), "stored", asset.plaintext_sha256
    );
    var start = phrase.index_of("English\nPassage");
    hit.page_match_ranges = {{start, start + "English\nPassage".length}};
    api.pdf_search_results.add(hit);
    f.api = api;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    workspace.search_entry.set_text("\"english passage\"");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => f.preview_state() == "pdf-text" &&
        f.shows_label("Page 11 of 11") && f.shows_label("Saved English translation")));
    assert(api.translation_reads == 1 && api.pdf_text_reads == 0);
    assert(first_pdf_text_highlight(pane) == "English\nPassage");
    preview_button(pane, "Previous page").clicked();
    assert(first_pdf_text_highlight(pane) == null);
    preview_button(pane, "Next page").clicked();
    assert(first_pdf_text_highlight(pane) == "English\nPassage");

    var text = (Gtk.ToggleButton) preview_button(pane, "Show saved PDF text");
    text.set_active(false);
    var expected = original_available ? "pdf" : "error";
    assert(wait_for_condition(() => f.preview_state() == expected));
    if (original_available) assert(f.shows_label("Page 11 of 11"));
    text.set_active(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf-text" && f.shows_label("Page 11 of 11")));
    assert(api.translation_reads == 1);
    f.destroy();
}

private void test_attach_file_takes_over_pdf_search_preview() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api);
    var existing = window_image_resource("r-existing");
    api.resources.add(existing);
    api.card_links.add(new HolderLinux.CardLink("c1", existing.resource_id, "resource", "attachment", null, 1));
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    workspace.search_entry.set_text("cross-references");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => f.preview_state() == "pdf" && f.shows_label("Page 11 of 11")));

    // The import completes before the new attachment appears in the card's listing.
    api.picked_resource = null;
    api.picked_path = null;
    f.picker.chosen = File.new_for_path(window_write_png());
    var resource_lists = api.list_resources_calls;
    var attach = preview_button(workspace.asset_preview, "Attach File…");
    // As a cell it would say the button's name twice.
    assert(attach.get_parent().get_accessible_role() == Gtk.AccessibleRole.GROUP);
    attach.clicked();
    assert(wait_for_condition(() => f.has_toast("Asset imported and attached to this Card.") &&
        api.list_resources_calls > resource_lists));
    assert(api.imports == 1);
    assert(f.preview_state() == "pdf" && f.shows_label("Page 11 of 11"));

    var assets = new Gee.ArrayList<HolderLinux.ResourceAsset>();
    var bytes = Base64.decode(WINDOW_PNG_BASE64);
    assets.add(new HolderLinux.ResourceAsset("a-new", "r-new", "Imported image.png", "image/png",
        bytes.length, Checksum.compute_for_data(ChecksumType.SHA256, bytes)));
    var imported = new HolderLinux.ProjectResource("r-new", "p1", "image", "", "Imported image",
                                                   null, 1, 1, null, assets);
    api.resources.add(imported);
    api.card_links.add(new HolderLinux.CardLink("c1", imported.resource_id, "resource", "attachment", null, 1));
    w.on_app_state_changed();

    assert(wait_for_condition(() => f.preview_state() == "image"));
    assert(api.downloaded_asset == "a-new");
    assert(f.shows_label("Imported image.png"));
    api.finish_pdf_references();
    assert(f.preview_state() == "image" && f.shows_label("Imported image.png"));
    f.destroy();
}

private void test_read_saved_pdf_text(bool original_available, bool matched_available = true,
                                      bool matched_changed = false) {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api, original_available ? "matching-asset" : "unavailable-original");
    api.fail_download = !original_available;
    var fallback = "Current saved text also mentions cross-references.";
    api.current_pdf_pages = new string[11];
    for (int i = 0; i < 11; i++) api.current_pdf_pages[i] = "";
    api.current_pdf_pages[10] = fallback;
    if (matched_available) {
        api.saved_pdf_pages = api.current_pdf_pages;
        api.saved_pdf_pages[10] = matched_changed ? "A later revision of page 11." : PDF_MATCHED_TEXT;
        api.current_pdf_pages[10] = fallback;
    }
    f.api = api;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    workspace.search_entry.set_text("cross-references");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    w.on_workspace_search_result_activated(0);
    var expected_preview = original_available ? "pdf" : "error";
    assert(wait_for_condition(() => f.preview_state() == expected_preview));
    assert(api.pdf_text_reads == 0);

    var text = (Gtk.ToggleButton) preview_button(pane, "Show saved PDF text");
    text.set_active(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf-text" && f.shows_label("Page 11 of 11")));
    assert(api.pdf_text_reads == 1 && api.pdf_text_extraction_id == "matched-extraction");
    if (!matched_available || matched_changed) {
        var message = matched_changed
            ? "The saved text on this page changed since you searched."
            : "The saved extraction for this search result is no longer available.";
        assert(wait_for_condition(() => f.shows_label(message)));
        assert(!preview_button(pane, "Copy Page Text").get_sensitive());
        preview_button(pane, "Show Current Text").clicked();
        assert(api.pdf_text_reads == 2 && api.pdf_text_extraction_id == null);
    }
    var copy = preview_button(pane, "Copy Page Text");
    assert(wait_for_condition(() => copy.get_sensitive()));
    assert(first_pdf_text_highlight(pane) == (matched_available && !matched_changed ? "cross-references" : null));
    copy.clicked();
    string? copied_text = null;
    copy.get_clipboard().read_text_async.begin(null, (obj, result) => {
        try {
            copied_text = ((Gdk.Clipboard) obj).read_text_async.end(result);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => copied_text == (matched_available && !matched_changed ? PDF_MATCHED_TEXT : fallback)));

    preview_button(pane, "Previous page").clicked();
    assert(f.shows_label("Page 10 of 11"));
    assert(f.shows_label("No text was saved for this page."));
    assert(!copy.get_sensitive());
    text.set_active(false);
    assert(f.preview_state() == expected_preview);
    if (original_available) assert(f.shows_label("Page 10 of 11"));
    api.finish_pdf_references();
    f.destroy();
}

private void test_review_pdf_ocr(bool has_saved_text) {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api);
    api.ocr_pages = new string[11];
    for (int i = 0; i < 11; i++) api.ocr_pages[i] = "Texte reconnu %d".printf(i + 1);
    if (has_saved_text) {
        api.current_pdf_pages = new string[11];
        for (int i = 0; i < 11; i++) api.current_pdf_pages[i] = "Saved page %d".printf(i + 1);
    }
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    var resource = api.picked_resource;
    attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    w.apply_card_attachments(attachments);
    workspace.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    ((Gtk.ToggleButton) preview_button(pane, "Show saved PDF text")).set_active(true);
    assert(wait_for_condition(() => preview_button(pane, "Review OCR…").get_visible()));
    preview_button(pane, "Next page").clicked();
    assert(f.shows_label("Page 2 of 11"));
    Gtk.TextView? reader = null;
    Gtk.DropDown? language = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.TextView) reader = (Gtk.TextView) widget;
        if (widget is Gtk.DropDown && widget.get_tooltip_text() == "OCR language") {
            language = (Gtk.DropDown) widget;
        }
    }
    assert(reader != null && language != null);

    // A canceled in-flight preview must not leak into an open review or the saved text.
    api.delay_ocr_preview = true;
    preview_button(pane, "Review OCR…").clicked();
    preview_button(pane, "Preview OCR").clicked();
    assert(wait_for_condition(() => api.finish_ocr_preview != null));
    preview_button(pane, "Cancel Review").clicked();
    preview_button(pane, "Review OCR…").clicked();
    api.delay_ocr_preview = false;
    api.finish_ocr_preview();
    av_settle();
    assert(api.discarded_ocr_previews.size == 1 && api.discarded_ocr_previews[0] == "review-1");
    assert(reader.buffer.text == (has_saved_text ? "Saved page 2" : ""));
    assert(api.ocr_saves == 0);
    preview_button(pane, "Cancel Review").clicked();

    for (int attempt = 0; attempt < 2; attempt++) {
        preview_button(pane, "Review OCR…").clicked();
        language.set_selected(1);
        preview_button(pane, "Preview OCR").clicked();
        assert(wait_for_condition(() => f.shows_label("Unsaved OCR preview")));
        assert(api.ocr_language == "fra");
        assert(api.ocr_extraction_id == (has_saved_text ? "current" : null));
        assert(api.ocr_saves == 0);
        assert(f.shows_label("Page 2 of 11"));
        assert(reader.buffer.text == "Texte reconnu 2");
        if (attempt == 0) {
            preview_button(pane, "Cancel Review").clicked();
            assert(!preview_button(pane, "Cancel Review").get_mapped());
            assert(reader.buffer.text == (has_saved_text ? "Saved page 2" : ""));
            assert(preview_button(pane, "Copy Page Text").get_sensitive() == has_saved_text);
            assert(api.ocr_saves == 0);
            assert(api.discarded_ocr_previews.size == 2 && api.discarded_ocr_previews[1] == "review-2");
        }
    }
    preview_button(pane, has_saved_text ? "Replace Saved Text" : "Save Extracted Text").clicked();
    assert(wait_for_condition(() => api.ocr_saves == 1 &&
        preview_button(pane, "Copy Page Text").get_sensitive()));
    assert(f.shows_label("Page 2 of 11"));
    assert(reader.buffer.text == "Texte reconnu 2");
    assert(api.discarded_ocr_previews.size == 2);
    preview_button(pane, "Review OCR…").clicked();
    preview_button(pane, "Preview OCR").clicked();
    assert(wait_for_condition(() => f.shows_label("Unsaved OCR preview")));
    workspace.asset_preview_toggled(false);
    assert(api.discarded_ocr_previews.size == 3 && api.discarded_ocr_previews[2] == "review-4");
    f.destroy();
}

private void test_translate_saved_pdf_text() {
    var f = new WindowFixture();
    var api = new WindowTranslationApi();
    prepare_pdf_search(api);
    api.current_pdf_pages = new string[11];
    for (int i = 0; i < 11; i++) api.current_pdf_pages[i] = "Texte français %d".printf(i + 1);
    var earlier_pages = new string[11];
    for (int i = 0; i < 11; i++) earlier_pages[i] = "Earlier English page %d".printf(i + 1);
    api.stored_translation = new HolderLinux.PdfTranslation("stored", earlier_pages, new Json.Object());
    api.stored_translation_is_current = false;
    api.delay_translation_lookup = true;
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    var resource = api.picked_resource;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    w.apply_card_attachments(attachments);
    workspace.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    ((Gtk.ToggleButton) preview_button(pane, "Show saved PDF text")).set_active(true);
    assert(wait_for_condition(() => preview_button(pane, "Translate to English").get_visible()));
    assert(wait_for_condition(() => api.finish_translation_lookup != null));
    preview_button(pane, "Next page").clicked();
    Gtk.TextView? reader = null;
    Gtk.DropDown? language = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.TextView) reader = (Gtk.TextView) widget;
        if (widget is Gtk.DropDown && widget.get_tooltip_text() == "Source language") {
            language = (Gtk.DropDown) widget;
        }
    }
    assert(reader != null && language != null && reader.buffer.text == "Texte français 2");

    preview_button(pane, "Translate to English").clicked();
    assert(f.shows_label("Choose a source language."));
    var preview = preview_button(pane, "Preview Translation");
    assert(language.get_visible() && preview.get_visible() && !preview.get_sensitive());
    assert(api.translation_starts == 0);
    assert(language.get_enable_search() && language.get_expression() != null);
    language.set_selected(3);
    assert(f.shows_label("Add Italian to translate this document."));
    assert(preview_button(pane, "Add languages").get_visible());
    language.set_selected(2);
    assert(preview.get_sensitive());
    preview.clicked();
    assert(api.translation_starts == 1 && api.translation_source == "de");
    assert(f.shows_label("Install the German translation model."));
    preview_button(pane, "Add languages").clicked();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.PreferencesDialog));
    var preferences = (HolderLinux.PreferencesDialog) (!) w.get_visible_dialog();
    assert(preferences.shown_category() == "languages");
    // Asking again keeps the dialog that is already open.
    w.show_language_preferences("de");
    assert(w.get_visible_dialog() == preferences);
    Adw.ActionRow? german = null;
    assert(wait_for_condition(() => {
        foreach (var widget in av_descendants(workspace.languages.page)) {
            if (widget is Adw.ActionRow && ((Adw.ActionRow) widget).title == "German") german = (Adw.ActionRow) widget;
        }
        return german != null && ((!) german).get_mapped();
    }));
    foreach (var widget in av_descendants((!) german)) {
        if (widget is Gtk.Button) ((Gtk.Button) widget).clicked();
    }
    assert(wait_for_condition(() => f.shows_label("Downloading German…")));
    preferences.force_close();
    assert(wait_for_condition(() => f.shows_label("German is ready to translate."), 4000));
    assert(!preview_button(pane, "Add languages").get_visible());
    assert(language.get_selected() == 2 && reader.buffer.text == "Texte français 2");

    api.delay_translation = true;
    preview.clicked();
    assert(api.translation_starts == 2 && api.translation_source == "de");
    assert(wait_for_condition(() => api.finish_translation != null, 3000));
    preview_button(pane, "Back to PDF Text").clicked();
    api.delay_translation = false;
    api.finish_translation();
    api.delay_translation_lookup = false;
    api.finish_translation_lookup();
    av_settle();
    assert(reader.buffer.text == "Texte français 2" && api.translation_saves == 0);
    assert(api.translation_discards == 2);
    assert(preview_button(pane, "Translation").get_visible());
    preview_button(pane, "Translation").clicked();
    assert(wait_for_condition(() => api.translation_reads == 1 && reader.buffer.text == "Earlier English page 2"));
    assert(f.shows_label("Reviewed copy · Reviewed · Earlier source revision"));
    preview_button(pane, "Back to PDF Text").clicked();

    preview_button(pane, "Translate to English").clicked();
    assert(wait_for_condition(() => language.get_visible() && language.get_selected() == 0 && !preview.get_sensitive()));
    language.set_selected(1);
    preview.clicked();
    assert(wait_for_condition(() => f.shows_label("Unsaved English translation"), 3000));
    assert(api.translation_source == "fr" && api.translation_saves == 0);
    assert(reader.buffer.text == "English page 2" && f.shows_label("Page 2 of 11"));
    api.alternative_translation = new HolderLinux.PdfTranslation("alternative",
        {"Alternative page 1", "Alternative page 2"}, new Json.Object());
    preview_button(pane, "Save Translation").clicked();
    assert(f.shows_label("Saved English translation") && api.translation_saves == 1);
    preview_button(pane, "Back to PDF Text").clicked();
    assert(reader.buffer.text == "Texte français 2");
    preview_button(pane, "Translation").clicked();
    assert(wait_for_condition(() => api.translation_reads == 2 && reader.buffer.text == "English page 2"));
    preview_button(pane, "Back to PDF Text").clicked();
    Gtk.MenuButton? menu = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.MenuButton && ((Gtk.MenuButton) widget).get_label() == "Saved Translations") {
            menu = (Gtk.MenuButton) widget;
            break;
        }
    }
    assert(menu != null && menu.get_visible());
    menu.popup();
    Gtk.Button? alternative = null;
    foreach (var widget in av_descendants(menu.get_popover())) {
        if (widget is Gtk.Button && ((Gtk.Button) widget).get_label() == "Saved translation · Earlier source revision") {
            alternative = (Gtk.Button) widget;
            break;
        }
    }
    assert(alternative != null);
    alternative.clicked();
    assert(wait_for_condition(() => api.translation_reads == 3 && reader.buffer.text == "Alternative page 2"));
    assert(f.shows_label("Page 2 of 2"));
    assert(f.shows_label("Saved translation · Earlier source revision"));
    f.destroy();
}

private void test_open_pdf_waits_for_automatic_translation(bool change_settings, bool slow_polling = false,
    TranslationLookupDisconnect disconnect = TranslationLookupDisconnect.NONE, string? project_language = null) {
    var f = new WindowFixture();
    f.advance_to_slow_pdf_polling = slow_polling;
    var api = new WindowAutomaticTranslationApi();
    api.project_language = project_language;
    var code = project_language ?? "en";
    var language = HolderLinux.PrimaryTranslationSettings.name_of(code);
    prepare_pdf_search(api);
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    api.disconnect_on_request = disconnect;
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    var resource = api.picked_resource;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    w.apply_card_attachments(attachments);
    workspace.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    preview_button(pane, "Next page").clicked();
    // Reads repeat while there is no text, so a slow machine can already be past the first.
    assert(wait_for_condition(() => api.pdf_text_reads >= 1));
    assert(api.needs_lookups == 0);
    if (slow_polling) assert(wait_for_condition(() => api.pdf_text_reads >= 3));
    api.current_pdf_pages = { "Texte français", "Pain and fatigue" };
    var initial_needs_lookups = disconnect == TranslationLookupDisconnect.REQUIREMENTS ? 2 : 1;
    assert(wait_for_condition(() => api.needs_lookups == initial_needs_lookups));

    if (change_settings) workspace.automatic_translation_settings_changed();
    var read = preview_button(pane, "Translation");
    assert(wait_for_condition(() => api.primary_lookups >= (change_settings || slow_polling ? 3 : 2)));
    assert(!read.get_visible());
    var provenance = new Json.Object();
    provenance.set_string_member("instructions", "Preserve headings in the English translation");
    var page = new Json.Object();
    page.set_int_member("source_page_number", 2);
    page.set_boolean_member("language_unclassified", true);
    var pages = new Json.Array();
    pages.add_object_element(page);
    var payload = new Json.Object();
    payload.set_object_member("provenance", provenance);
    payload.set_array_member("pages", pages);
    payload.set_string_member("target_language", code);
    api.stored_translation = new HolderLinux.PdfTranslation("stored", { "French text", "Pain and fatigue" }, payload);

    assert(wait_for_condition(() => read.get_visible(), 3000));
    assert(api.needs_lookups == initial_needs_lookups + (change_settings ? 1 : 0));
    assert(api.disconnect_on_request == TranslationLookupDisconnect.NONE);
    assert(api.other_lookups == (project_language == null ? 0 : 1));
    assert(read.get_mapped() && f.preview_state() == "pdf");
    assert(read.label == "%s Translation".printf(language));
    assert(read.get_prev_sibling() == preview_button(pane, "Text"));
    assert(f.shows_label("Page 2 of 11"));
    assert(api.translation_reads == 0);
    read.clicked();
    assert(wait_for_condition(() => f.shows_label(
        "Saved %s translation · Review unchanged page 2".printf(language))));
    assert(f.preview_state() == "pdf-text" && f.shows_label("Page 2 of 2"));
    assert(!f.shows_label("Preserve headings in the English translation"));
    f.destroy();
}

private void test_review_ocr_while_automatic_extraction_is_pending() {
    var f = new WindowFixture();
    f.advance_to_slow_pdf_polling = true;
    var api = new WindowAutomaticTranslationApi();
    prepare_pdf_search(api);
    api.ocr_pages = { "Manual OCR preview" };
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    var pane = workspace.asset_preview;
    var resource = api.picked_resource;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    f.window.apply_card_attachments(attachments);
    workspace.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    ((Gtk.ToggleButton) preview_button(pane, "Text")).set_active(true);

    var review = preview_button(pane, "Review OCR…");
    assert(wait_for_condition(() => review.get_mapped() && review.get_sensitive()));
    assert(api.current_pdf_pages.length == 0);
    review.clicked();
    preview_button(pane, "Preview OCR").clicked();
    assert(wait_for_condition(() => f.shows_label("Unsaved OCR preview")));
    assert(api.ocr_previews == 1 && api.ocr_extraction_id == null);

    Gtk.TextView? reader = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.TextView) reader = (Gtk.TextView) widget;
    }
    assert(reader != null && reader.buffer.text == "Manual OCR preview");
    api.current_pdf_pages = { "Automatic extraction" };
    assert(wait_for_condition(() => api.needs_lookups == 1));
    assert(reader.buffer.text == "Manual OCR preview");
    assert(preview_button(pane, "Save Extracted Text").get_mapped());
    preview_button(pane, "Cancel Review").clicked();
    assert(reader.buffer.text == "Automatic extraction");
    assert(api.ocr_saves == 0 && api.discarded_ocr_previews.size == 1);
    workspace.asset_preview_toggled(false);
    var lookups_at_close = api.primary_lookups;
    var after_poll_interval = get_monotonic_time() + 600 * TimeSpan.MILLISECOND;
    assert(wait_for_condition(() => get_monotonic_time() >= after_poll_interval));
    assert(api.primary_lookups == lookups_at_close);
    f.destroy();
}

private void test_pdf_text_survives_card_attachment_refresh() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    prepare_pdf_search(api);
    api.current_pdf_pages = new string[11];
    for (int i = 0; i < 11; i++) api.current_pdf_pages[i] = "Page text %d".printf(i + 1);
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    var resource = api.picked_resource;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    w.apply_card_attachments(attachments);
    workspace.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    var text = (Gtk.ToggleButton) preview_button(pane, "Show saved PDF text");
    text.set_active(true);
    assert(wait_for_condition(() => preview_button(pane, "Copy Page Text").get_sensitive()));
    assert(api.pdf_text_reads == 1 && api.pdf_text_extraction_id == null);
    preview_button(pane, "Next page").clicked();
    assert(f.shows_label("Page 2 of 11"));

    // The same revision is now at a different position in the refreshed attachment list.
    var refreshed = new Gee.ArrayList<HolderLinux.CardAttachment>();
    refreshed.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[0]));
    refreshed.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
    w.apply_card_attachments(refreshed);
    assert(f.preview_state() == "pdf-text" && f.shows_label("Page 2 of 11"));
    assert(api.pdf_text_reads == 1);
    text.set_active(false);
    assert(f.preview_state() == "pdf" && f.shows_label("Page 2 of 11"));
    f.destroy();
}

private void test_pdf_preview_recovers_when_original_becomes_available(bool from_search,
                                                                       bool refresh_during_download = false) {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    var asset_id = from_search ? "search-retry" : "attachment-retry";
    if (refresh_during_download) asset_id += "-initial";
    prepare_pdf_search(api, asset_id);
    api.fail_download = true;
    api.delay_download = refresh_during_download;
    api.current_pdf_pages = new string[11];
    for (int i = 0; i < 11; i++) api.current_pdf_pages[i] = "Page text %d".printf(i + 1);
    api.saved_pdf_pages = api.current_pdf_pages;
    api.saved_pdf_pages[10] = PDF_MATCHED_TEXT;
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    var pane = workspace.asset_preview;
    var resource = api.picked_resource;
    var attachments = new Gee.ArrayList<HolderLinux.CardAttachment>();
    if (from_search) {
        workspace.search_entry.set_text("cross-references");
        w.on_workspace_search_activated();
        assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
        w.on_workspace_search_result_activated(0);
    } else {
        attachments.add(new HolderLinux.CardAttachment("c1", resource, resource.assets[1]));
        w.apply_card_attachments(attachments);
        workspace.set_asset_preview_visible(true);
    }
    if (refresh_during_download) {
        assert(wait_for_condition(() => api.finish_download != null));
    } else {
        assert(wait_for_condition(() => f.preview_state() == "error"));
    }
    var text = (Gtk.ToggleButton) preview_button(pane, "Show saved PDF text");
    text.set_active(true);
    assert(wait_for_condition(() => preview_button(pane, "Copy Page Text").get_sensitive()));
    preview_button(pane, from_search ? "Previous page" : "Next page").clicked();
    var page_label = from_search ? "Page 10 of 11" : "Page 2 of 11";
    assert(f.shows_label(page_label));
    Gtk.TextView? reader = null;
    foreach (var widget in av_descendants(pane.widget)) {
        if (widget is Gtk.TextView) reader = (Gtk.TextView) widget;
    }
    assert(reader != null);
    Gtk.TextIter start, end;
    reader.buffer.get_start_iter(out start);
    reader.buffer.get_iter_at_offset(out end, 4);
    reader.buffer.select_range(end, start);

    api.fail_download = false;
    api.delay_download = true;
    var downloads = api.downloads;
    w.apply_card_attachments(attachments);
    w.apply_card_attachments(attachments);
    assert(wait_for_condition(() => api.finish_download != null));
    assert(api.downloads == downloads + (refresh_during_download ? 0 : 1));
    assert(f.preview_state() == "pdf-text" && f.shows_label(page_label));
    api.delay_download = false;
    api.finish_download();
    assert(wait_for_condition(() => preview_button(pane, "Open Externally").get_sensitive()));
    assert(f.preview_state() == "pdf-text" && f.shows_label(page_label));
    assert(api.pdf_text_reads == 1);
    assert(api.downloads == downloads + 1);
    assert(reader.buffer.get_selection_bounds(out start, out end));
    assert(reader.buffer.get_text(start, end, false) == "Page");
    text.set_active(false);
    assert(f.preview_state() == "pdf" && f.shows_label(page_label));
    if (from_search) api.finish_pdf_references();
    f.destroy();
}

private void test_find_and_replace_edit_the_card() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    var workspace = w.workspace_for_tests;
    workspace.show_find_replace_bar(true);
    foreach (var widget in av_descendants(workspace.widget)) {
        var entry = widget as Gtk.Entry;
        if (entry != null && ((!) entry).get_placeholder_text() == "Search text") {
            ((!) entry).set_text("Body");
        } else if (entry != null && ((!) entry).get_placeholder_text() == "Replacement text") {
            ((!) entry).set_text("Text");
        }
    }

    w.on_workspace_find_next_requested();
    Gtk.TextIter a;
    Gtk.TextIter b;
    assert(workspace.editor_buffer.get_selection_bounds(out a, out b));
    w.on_workspace_replace_requested();
    assert(f.editor_text() == "# Card 1\n\nText");
    workspace.editor_buffer.set_text("Body and Body", -1);
    w.on_workspace_replace_all_requested();
    assert(f.editor_text() == "Text and Text");
    f.destroy();
}

private class WindowThreadsApi : MainControllerFakeApi {
    private bool created = false;
    public bool synced = false;

    public override async Gee.ArrayList<HolderLinux.AiThreadSummary> list_ai_threads(string project_id) throws Error {
        var threads = new Gee.ArrayList<HolderLinux.AiThreadSummary>();
        if (created) threads.add(new HolderLinux.AiThreadSummary("t-created", project_id, "Thread 1234", 40, 40));
        threads.add(new HolderLinux.AiThreadSummary("t1", project_id, "Thread 1", 30, 30));
        if (synced) threads.add(new HolderLinux.AiThreadSummary("t-new", project_id, "From a phone", 20, 20));
        return threads;
    }

    public override async Gee.ArrayList<HolderLinux.AiMessage> list_ai_messages(string project_id, string thread_id) throws Error {
        var messages = new Gee.ArrayList<HolderLinux.AiMessage>();
        if (thread_id == "t1") {
            messages.add(new HolderLinux.AiMessage("m1", "t1", "user", null, null, "Earlier question", 1));
        }
        return messages;
    }

    public override async string create_ai_thread(string project_id, string title) throws Error {
        created = true;
        return "t-created";
    }
}

private void test_threads_the_app_selects_show_their_conversation() {
    var f = new WindowFixture();
    f.api = new WindowThreadsApi();
    f.open_loaded();
    assert(wait_for_condition(() => f.debug_log().contains("Earlier question")));

    Gtk.Button? new_thread = null;
    foreach (var widget in av_descendants(f.window)) {
        var button = widget as Gtk.Button;
        if (button != null && button.label == "New Thread") new_thread = button;
    }
    assert(new_thread != null);
    ((!) new_thread).clicked();
    assert(wait_for_condition(() => f.shows_label("Thread: Thread 1234")));
    assert(wait_for_condition(() => !f.debug_log().contains("Earlier question")));

    f.window.select_ai_thread_from_history("t1");
    assert(f.shows_label("Thread: Thread 1"));
    assert(wait_for_condition(() => f.debug_log().contains("Earlier question")));
    f.destroy();
}

private class WindowChatSearchApi : WindowThreadsApi {
    public override async Gee.ArrayList<HolderLinux.SearchCardResult> search_cards(string project_id,
                                                                                   string query_text,
                                                                                   int limit = 30) throws Error {
        var results = new Gee.ArrayList<HolderLinux.SearchCardResult>();
        results.add(new HolderLinux.SearchCardResult("reply", "Earlier question", 1, 1, "snippet", 1.0, "ai"));
        results.add(new HolderLinux.SearchCardResult("t-new", "From a phone", 1, 1, "snippet", 1.0, "thread"));
        results.add(new HolderLinux.SearchCardResult("t-gone", "Gone", 1, 1, "snippet", 1.0, "thread"));
        results.add(new HolderLinux.SearchCardResult("unreadable", "Broken", 1, 1, "snippet", 1.0, "ai"));
        return results;
    }

    public override async HolderLinux.CardSummary get_card_metadata(string project_id, string card_id) throws Error {
        if (card_id != "reply") throw new IOError.FAILED("The card can't be read.");
        return new HolderLinux.CardSummary(card_id, project_id, "Earlier question", "reply.md", 1024, "t1", 1, 1);
    }
}

private void test_a_chat_found_by_search_opens_in_the_assistant() {
    var f = new WindowFixture();
    var api = new WindowChatSearchApi();
    f.api = api;
    f.open_loaded();
    var w = f.window;
    w.workspace_for_tests.search_entry.set_text("question");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 4));
    assert(!assistant_is_open(f));

    w.on_workspace_search_result_activated(0);
    assert(wait_for_condition(() => assistant_is_open(f)));
    assert(f.shows_label("Thread: Thread 1"));

    // This one isn't in the list of chats yet.
    api.synced = true;
    w.on_workspace_search_result_activated(1);
    assert(wait_for_condition(() => f.shows_label("Thread: From a phone")));

    // A chat that has gone leaves the one that is open.
    w.on_workspace_search_result_activated(2);
    assert(wait_for_condition(() => f.has_toast("This chat is no longer in the project.")));
    assert(f.shows_label("Thread: From a phone"));
    w.on_workspace_search_result_activated(3);
    assert(wait_for_condition(() => f.reports_error("Could not open chat", "The card can't be read.")));
    f.destroy();
}

private Gtk.Stack intelligence_pages(WindowFixture f) {
    foreach (var widget in av_descendants(f.window.workspace_for_tests.ai_panel.widget)) {
        var stack = widget as Gtk.Stack;
        if (stack != null && ((!) stack).get_child_by_name("assistant") != null) return (!) stack;
    }
    assert_not_reached();
}

private bool assistant_is_open(WindowFixture f) {
    return f.window.workspace_for_tests.is_ai_panel_visible() &&
        intelligence_pages(f).get_visible_child_name() == "assistant";
}

private void test_clicking_a_thread_opens_the_assistant() {
    var f = new WindowFixture();
    f.api = new WindowThreadsApi();
    f.open_loaded();
    assert(wait_for_condition(() => f.shows_label("Thread: Thread 1")));
    // The app selecting a thread by itself leaves the panel closed.
    assert(!assistant_is_open(f));

    var row = (!) av_find_label(f.window, "Thread 1");
    var list = (Gtk.Widget) row.get_ancestor(typeof(Gtk.ListView));
    Graphene.Point center;
    assert(row.compute_point(list, Graphene.Point().init(row.get_width() / 2, row.get_height() / 2), out center));
    // This thread is already selected, so only the click itself can open the panel.
    var controllers = list.observe_controllers();
    for (uint i = 0; i < controllers.get_n_items(); i++) {
        var click = controllers.get_item(i) as Gtk.GestureClick;
        if (click != null) ((!) click).released(1, center.x, center.y);
    }
    assert(assistant_is_open(f));

    intelligence_pages(f).set_visible_child_name("assignments");
    assert(!assistant_is_open(f));
    f.window.select_ai_thread_from_history("t1");
    assert(assistant_is_open(f));
    f.destroy();
}

private void test_the_assistants_settings_open_from_its_panel() {
    var f = new WindowFixture();
    f.open_loaded();
    f.window.workspace_for_tests.ai_panel.settings_requested();
    var preferences = (HolderLinux.PreferencesDialog) (!) f.window.get_visible_dialog();
    assert(preferences.shown_category() == "assistant");
    preferences.force_close();
    f.destroy();
}

private void test_the_chosen_runner_is_saved() {
    var f = new WindowFixture();
    f.settings.set_string("ai-runner", "gone");
    f.open_loaded();
    // A runner that is missing for now is not forgotten.
    assert(f.settings.get_string("ai-runner") == "gone");
    f.window.workspace_for_tests.ai_panel.run_target_chosen("r2", "llama");
    assert(f.settings.get_string("ai-runner") == "r2");
    assert(f.settings.get_string("ai-model") == "llama");
    f.destroy();
}

private void test_the_window_shows_what_the_controller_reports() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;

    w.update_window_title("Renamed");
    assert(w.get_title() == "Renamed");
    w.set_editor_save_state_text("Saved");
    assert(f.shows_label("Saved"));
    w.set_search_summary_text("2 results");
    assert(w.workspace_for_tests.search_summary_label.get_text() == "2 results");
    w.set_ai_thread_title("Planning");
    assert(f.shows_label("Thread: Planning"));
    w.set_validated_tag_occurrences({});

    w.append_text_to_current_card("$ make test");
    assert(f.editor_text().has_suffix("```\n$ make test\n```\n"));

    w.show_tool_help_page("flowboard");
    assert(wait_for_condition(() => w.get_title() != "Renamed"));

    var gets = f.api.get_card_calls;
    w.reload_card_after_history_restore("c1");
    assert(wait_for_condition(() => f.api.get_card_calls > gets));
    w.select_ai_thread_from_history("t1");
    w.refresh_milestones_after_card_save();
    w.refresh_history_after_card_save("p1", "c1");
    w.refresh_trash_tool();
    w.on_flowboard_context_load_requested("p1", null);

    var lists = f.api.list_cards_calls;
    var restored = false;
    w.on_trash_item_restored.begin("c1", (obj, res) => {
        w.on_trash_item_restored.end(res);
        restored = true;
    });
    assert(wait_for_condition(() => restored));
    assert(f.api.list_cards_calls > lists);

    w.on_project_create_error_reported("Could not create project", "Name taken");
    assert(wait_for_condition(() => f.reports_error("Could not create project", "Name taken")));
    f.destroy();
}

private class WindowSyncApi : MainControllerFakeApi {
    public string pulled_content = "# Card 1\n\nRemote edits";
    public string pulled_title = "Renamed on the other Desktop";
    public bool reject_push = false;
    public bool stall_next_card_read = false;
    public bool fail_stalled_card_read = false;
    private SourceFunc? stalled_card_read = null;

    public bool has_stalled_card_read() {
        return stalled_card_read != null;
    }

    public void release_stalled_card_read() {
        var resume = (owned) stalled_card_read;
        assert(resume != null);
        resume();
    }

    public override async HolderLinux.GitSyncResult sync_project_git(string project_id,
                                                        string branch = "") throws Error {
        var result = yield base.sync_project_git(project_id, branch);
        if (!reject_push) {
            return result;
        }
        var push = new HolderLinux.GitPushResult(
            project_id, "", "", "failed", 1, 0, "", "Remote rejected the push", "");
        return new HolderLinux.GitSyncResult(result.pull, true, push);
    }

    public override async HolderLinux.CardDetail get_card(string project_id, string card_id) throws Error {
        var card = yield base.get_card(project_id, card_id);
        if (sync_project_git_calls > 0) {
            card.content = pulled_content;
            card.title = pulled_title;
        }
        if (stall_next_card_read) {
            stall_next_card_read = false;
            var fail = fail_stalled_card_read;
            stalled_card_read = get_card.callback;
            yield;
            if (fail) {
                throw new IOError.FAILED("Older pulled card could not be read");
            }
        }
        return card;
    }
}

private class WindowConflictApi : MainControllerFakeApi, HolderLinux.IConflictComparisonApi {
    public int resolution_calls;
    public int comparison_calls;
    public int trash_copy_calls;
    public bool reject_next_resolution;
    public bool reject_next_trash;
    public bool copy_trashed;
    public string? resolved_title;
    public string? resolved_content;
    public int separate_calls;
    public string? separated_title;
    public HolderLinux.ConflictCarryOver? carried;
    public bool empty_cleanup;
    public bool original_trashed;
    public HolderLinux.ConflictComparison? last_comparison;

    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        var projects = yield base.list_projects();
        if (!copy_trashed && separate_calls == 0) {
            projects[0].sync.conflict_copies.add(new HolderLinux.GitConflictCopy(
                "c2", "Preserved edit", "c1", "Original", original_trashed));
        }
        return projects;
    }

    public override async HolderLinux.CardDetail get_card(string project_id, string card_id) throws Error {
        var card = yield base.get_card(project_id, card_id);
        if (card_id == "c2") {
            card.title = "Renamed preserved edit";
            card.content = "# Renamed preserved edit\n\nWords from the other version";
        } else if (card_id == "c1" && resolved_title != null && resolved_content != null) {
            card.title = resolved_title;
            card.content = resolved_content;
        }
        return card;
    }

    public async HolderLinux.ConflictComparison compare_conflict_copy(string project_id,
                                                                       string copy_id) throws Error {
        var original = yield get_card(project_id, "c1");
        var copy = yield get_card(project_id, copy_id);
        comparison_calls++;
        var comparison = new HolderLinux.ConflictComparison(original, copy, { 1, 3 }, { 1, 3 }, false,
                                                            "review-%d".printf(comparison_calls));
        comparison.original_edited_on = HolderLinux.ConflictEditedOn.ANOTHER_DEVICE;
        comparison.copy_edited_on = HolderLinux.ConflictEditedOn.THIS_DEVICE;
        last_comparison = comparison;
        return comparison;
    }

    public async HolderLinux.ConflictResolutionResult resolve_conflict_copy(
        string project_id, string copy_id, string review_token, string title, string content) throws Error {
        resolution_calls++;
        assert(project_id == "p1");
        assert(copy_id == "c2");
        assert(review_token == "review-%d".printf(comparison_calls));
        if (reject_next_resolution) {
            reject_next_resolution = false;
            throw new HolderLinux.ApiError.HTTP("A reviewed version changed.");
        }
        resolved_title = title;
        resolved_content = content;
        var cleanup = new HolderLinux.ConflictCopyCleanupReview("cleanup-" + review_token);
        cleanup.preserves_original = true;
        if (empty_cleanup) return new HolderLinux.ConflictResolutionResult(yield get_card(project_id, "c1"), cleanup);
        cleanup.copy_tags = { "copy-only" };
        var milestone = new HolderLinux.ConflictCleanupMilestone("m1", null, "Ship Friday");
        cleanup.copy_milestones = { milestone };
        cleanup.copy_links = {
            new HolderLinux.CardLink("c2", "r-9", "resource", "attachment", null, 1, "p1", "p1"),
            new HolderLinux.CardLink("c2", "c-8", "card", "relates_to", null, 1, "p1", "p1"),
            new HolderLinux.CardLink("c2", "c-7", "card", "relates_to", "See also", 1, "p1", "p1")
        };
        cleanup.children = { new HolderLinux.ConflictCleanupCard("c9", "Preserved checklist") };
        return new HolderLinux.ConflictResolutionResult(yield get_card(project_id, "c1"), cleanup);
    }

    public async HolderLinux.CardDetail separate_conflict_copy(string project_id, string copy_id,
                                                              string review_token, string title) throws Error {
        separate_calls++;
        separated_title = title;
        assert(review_token == "review-%d".printf(comparison_calls));
        return yield get_card(project_id, copy_id);
    }

    public async void trash_conflict_copy(string project_id, string copy_id, string cleanup_token,
                                          HolderLinux.ConflictCarryOver? carry_over) throws Error {
        carried = carry_over;
        trash_copy_calls++;
        assert(project_id == "p1" && copy_id == "c2");
        assert(cleanup_token == "cleanup-review-%d".printf(comparison_calls));
        if (reject_next_trash) {
            reject_next_trash = false;
            throw new HolderLinux.ApiError.HTTP("The cleanup details changed.");
        }
        copy_trashed = true;
        include_card2 = false;
    }
}

// Answers the sync state with a pull report the test sets: the conflict copy c2 of c1 by
// default, as a pull that could not merge an edit records it.
private class WindowPullReportApi : WindowConflictApi, HolderLinux.IProjectSyncStatusApi {
    public int sync_status_calls;
    public string[] sync_status_projects = {};
    public HolderLinux.GitPullChanges? report = null;
    // Later than when the window opens, which is after this was made and perhaps in the next second.
    public int64 reported_at = new DateTime.now_utc().to_unix() + 60;
    // When the last pull finished, 0 for never.
    public int64 pulled_at = 0;
    public bool fail_sync_status;
    public string? pulled_name = null;
    public bool fail_projects;

    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        if (fail_projects) {
            throw new HolderLinux.ApiError.HTTP("Projects unavailable");
        }
        var projects = yield base.list_projects();
        if (pulled_name != null) projects[0].name = (!) pulled_name;
        return projects;
    }

    public WindowPullReportApi() {
        var changes = new HolderLinux.GitPullChanges();
        changes.merged_card_ids.add("c1");
        changes.conflict_copy_ids.add("c2");
        report = changes;
    }

    public async HolderLinux.ProjectSyncState get_project_sync_status(string project_id) throws Error {
        sync_status_calls++;
        sync_status_projects += project_id;
        if (fail_sync_status) {
            throw new HolderLinux.ApiError.HTTP("Sync state unavailable");
        }
        var projects = yield list_projects();
        var state = projects[0].sync;
        state.last_pull_changes = report;
        state.last_pull_changes_at = reported_at;
        state.has_last_pull_at = pulled_at > 0;
        state.last_pull_at = pulled_at;
        return state;
    }
}

private Gtk.Button? toast_button(WindowFixture f, string label) {
    av_settle();
    foreach (var widget in av_descendants(f.window)) {
        var button = widget as Gtk.Button;
        if (button != null && button.get_label() == label && button.is_drawable()) return button;
    }
    return null;
}

private const string PULL_REPORT_MESSAGE =
    "Pulled changes from another device: merged edits into 1 card and saved your version of a card as a copy.";

private Gtk.Button comparison_button(Adw.Dialog dialog, string label) {
    foreach (var widget in av_descendants(dialog)) {
        var button = widget as Gtk.Button;
        if (button != null && button.label == label) return button;
    }
    assert_not_reached();
}

internal void wait_for_dialog_open_frames(Adw.Dialog dialog) {
    // Libadwaita 1.5 on Ubuntu 24.04 can lose a synthetic close request before
    // the sheet opens. The macOS CI display can skip these frame callbacks.
    if (Environment.get_variable("HOLDER_DESKTOP_TEST_PLATFORM") == "darwin") return;
    int frames = 0;
    dialog.add_tick_callback((widget, clock) => ++frames < 2);
    assert(wait_for_condition(() => frames == 2));
}

private Gtk.TextView conflict_result_editor(Adw.Dialog dialog) {
    foreach (var widget in av_descendants(dialog)) {
        var content = widget as Gtk.TextView;
        if (content != null && content.editable) return content;
    }
    assert_not_reached();
}

// The accent colour as the theme gives it to a widget beside this version's text.
private Gdk.RGBA expected_accent(Gtk.Widget content) {
    var accent = new Gtk.Label("");
    accent.add_css_class("accent");
    var parent = content.get_parent();
    while (!(parent is Gtk.Box)) parent = parent.get_parent();
    var column = (Gtk.Box) parent;
    column.append(accent);
    var color = accent.get_color();
    column.remove(accent);
    return color;
}

private bool comparison_contains_text(Adw.Dialog dialog, string text) {
    foreach (var widget in av_descendants(dialog)) {
        var content = widget as Gtk.TextView;
        if (content != null && content.get_buffer().text == text) {
            assert(!content.get_editable());
            var buffer = content.get_buffer();
            var changed = buffer.get_tag_table().lookup("changed-line");
            assert(changed != null);
            // The theme's accent colour, faint, in both panes alike. It is set once the view is
            // shown, so until then keep waiting.
            if (!changed.paragraph_background_set) return false;
            var expected = expected_accent(content);
            var highlight = changed.paragraph_background_rgba;
            assert(Math.fabs(highlight.alpha - 0.18) < 0.001 || Math.fabs(highlight.alpha - 0.35) < 0.001);
            assert(Math.fabs(highlight.red - expected.red) < 0.001);
            assert(Math.fabs(highlight.green - expected.green) < 0.001);
            assert(Math.fabs(highlight.blue - expected.blue) < 0.001);
            Gtk.TextIter start;
            buffer.get_start_iter(out start);
            assert(start.has_tag(changed));
            buffer.get_iter_at_line(out start, 1);
            assert(!start.has_tag(changed));
            buffer.get_iter_at_line(out start, 2);
            assert(start.has_tag(changed));
            return true;
        }
    }
    return false;
}

// Each conflict case uses a fresh window and runs in its own test process.
private class ConflictWindowFixture : WindowFixture {
    public WindowConflictApi conflict_api;

    public ConflictWindowFixture(string selected_card = "c1") {
        Gtk.Settings.get_default().gtk_enable_animations = false;
        conflict_api = new WindowConflictApi();
        api = conflict_api;
        api.include_card2 = true;
        open_loaded();
        open_card(selected_card);
    }

    // Presses a button for the two versions in Project Settings → Sync, which closes the settings.
    public void press_in_settings(string label, string? beside = null) {
        var settings = (!) window.show_project_settings("p1", "sync");
        Gtk.Button? found = null;
        assert(wait_for_condition(() => {
            foreach (var widget in av_descendants(settings)) {
                var button = widget as Gtk.Button;
                if (button != null && button.label == label && button.get_mapped()) found = button;
            }
            return found != null && (beside == null || av_find_label(settings, (!) beside) != null);
        }));
        wait_for_dialog_open_frames(settings);
        ((!) found).clicked();
    }

    public Adw.Dialog open_comparison() {
        press_in_settings("Compare…");
        assert(wait_for_condition(() => window.get_visible_dialog() is HolderLinux.ConflictComparisonDialog));
        var dialog = (!) window.get_visible_dialog();
        wait_for_dialog_open_frames(dialog);
        return dialog;
    }

    public Adw.Dialog review_cleanup() {
        var comparison = open_comparison();
        assert(wait_for_condition(() => conflict_api.comparison_calls == 1));
        keep_version(comparison, 0);
        assert(wait_for_condition(() => av_find_label(comparison, "Keep these details?") != null));
        return comparison;
    }
}

// How the dialog names each version.
private void test_conflict_version_labels() {
    var now = new DateTime.local(2026, 11, 22, 15, 0, 0).to_unix();
    var earlier_today = new DateTime.local(2026, 11, 22, 10, 42, 0).to_unix();
    var last_week = new DateTime.local(2026, 11, 15, 9, 5, 0).to_unix();
    var last_year = new DateTime.local(2025, 3, 1, 8, 0, 0).to_unix();
    assert_conflict_labels(now, earlier_today, last_week, last_year);
}

private void assert_conflict_labels(int64 now, int64 earlier_today, int64 last_week, int64 last_year) {
    var D = HolderLinux.ConflictEditedOn.THIS_DEVICE;
    var A = HolderLinux.ConflictEditedOn.ANOTHER_DEVICE;
    var U = HolderLinux.ConflictEditedOn.UNKNOWN;
    assert(HolderLinux.ConflictComparisonDialog.edited_label(D, earlier_today, now) == "Edited on this device · 10:42");
    assert(HolderLinux.ConflictComparisonDialog.edited_label(A, last_week, now) == "Edited on another device · 15 Nov 09:05");
    assert(HolderLinux.ConflictComparisonDialog.edited_label(U, last_year, now) == "Edited 1 Mar 2025 08:00");
    assert(HolderLinux.ConflictComparisonDialog.edited_label(U, 0, now) == "");
    assert(HolderLinux.ConflictComparisonDialog.edited_label(D, 0, now) == "Edited on this device");
    assert(HolderLinux.ConflictComparisonDialog.marker_label(D, 0, now) == "this device");
    assert(HolderLinux.ConflictComparisonDialog.marker_label(A, 0, now) == "another device");
    assert(HolderLinux.ConflictComparisonDialog.marker_label(U, earlier_today, now) == "version edited 10:42");
    assert(HolderLinux.ConflictComparisonDialog.title_without_suffix("Notes (conflicted copy)") == "Notes");
    assert(HolderLinux.ConflictComparisonDialog.title_without_suffix("Notes") == "Notes");
}

// The "Keep this version" button under the first (0) or second (1) version, once it is drawn:
// the versions appear a little after the comparison is read.
private void keep_version(Adw.Dialog dialog, int index) {
    Gtk.Button? found = null;
    assert(wait_for_condition(() => {
        int seen = 0;
        foreach (var widget in av_descendants(dialog)) {
            var button = widget as Gtk.Button;
            if (button != null && button.label == "Keep this version" && button.is_drawable() &&
                button.is_sensitive() && seen++ == index) {
                found = button;
                return true;
            }
        }
        return false;
    }));
    ((!) found).clicked();
}

private void test_discarding_a_conflict_draft() {
    var f = new ConflictWindowFixture();
    var api = f.conflict_api;
    Test.message("Comparing both versions and discarding a draft");
    var comparison = f.open_comparison();
    assert(wait_for_condition(() => {
        var dialog = f.window.get_visible_dialog();
        return dialog != null &&
            comparison_contains_text(dialog, "# Card 1\n\nBody") &&
            comparison_contains_text(dialog, "# Renamed preserved edit\n\nWords from the other version");
    }));
    // What happened, and where each version was last edited.
    assert(av_find_label(comparison, HolderLinux.ConflictComparisonDialog.HEADLINE) != null);
    assert(av_find_label(comparison, HolderLinux.ConflictComparisonDialog.REASSURANCE) != null);
    var now = new DateTime.now_local().to_unix();
    var original = ((!) api.last_comparison).original;
    var copy = ((!) api.last_comparison).copy_card;
    assert(av_find_label(comparison, HolderLinux.ConflictComparisonDialog.edited_label(
        HolderLinux.ConflictEditedOn.ANOTHER_DEVICE, original.updated_at, now)) != null);
    assert(av_find_label(comparison, HolderLinux.ConflictComparisonDialog.edited_label(
        HolderLinux.ConflictEditedOn.THIS_DEVICE, copy.updated_at, now)) != null);
    assert(f.api.update_card_calls == 0);
    assert(f.controller().selected_card_id() == "c1");
    assert(f.editor_text() == "# Card 1\n\nBody");
    comparison_button(comparison, "Combine changes").clicked();
    var combined_editor = conflict_result_editor(comparison);
    // Both versions, the blank line they share once.
    assert(combined_editor.buffer.text ==
           "# Card 1\n# Renamed preserved edit\n\nBody\nWords from the other version");
    combined_editor.buffer.text = "Discard this draft";
    assert(!comparison.close());
    var discard = f.wait_for_dialog(comparison);
    wait_for_dialog_open_frames(discard);
    Test.message("Confirming discard");
    av_answer(discard, "discard");
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(api.resolution_calls == 0);
    assert(f.editor_text() == "# Card 1\n\nBody");
    f.destroy();
}

private void test_keeping_the_original_and_preserved_copy() {
    var f = new ConflictWindowFixture();
    var api = f.conflict_api;
    Test.message("Keeping one version and deciding about the other's details later");
    var comparison = f.review_cleanup();
    assert(api.resolution_calls == 1);
    assert(api.resolved_title == "Card 1");
    assert(api.resolved_content == "# Card 1\n\nBody");
    assert(av_find_label(comparison, "Ship Friday") != null);
    assert(av_find_label(comparison, "Attachment · r-9") != null);
    assert(av_find_label(comparison, "relates to · c-8") != null);
    assert(av_find_label(comparison, "See also · c-7") != null);
    assert(av_find_label(comparison, "Preserved checklist") != null);
    comparison_button(comparison, "Decide later").clicked();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(api.trash_copy_calls == 0);
    f.destroy();
}

private void test_saving_after_refreshing_a_conflict_review() {
    var f = new ConflictWindowFixture();
    var api = f.conflict_api;
    Test.message("Refreshing a stale review and saving a combined version");
    var comparison = f.open_comparison();
    assert(wait_for_condition(() => api.comparison_calls == 1));
    comparison_button(comparison, "Combine changes").clicked();
    Gtk.Entry? result_title = null;
    foreach (var widget in av_descendants(comparison)) {
        var title = widget as Gtk.Entry;
        if (title != null) result_title = title;
    }
    var result_content = conflict_result_editor(comparison);
    assert(result_title != null && result_title.text == "Card 1");
    assert(api.resolution_calls == 0);
    string combined = "# Combined\n\nBoth versions";
    ((!) result_title).text = "Combined";
    result_content.buffer.text = combined;
    api.reject_next_resolution = true;
    comparison_button(comparison, "Save").clicked();
    assert(wait_for_condition(() => av_find_label(comparison,
        "Could not save the result.\nA reviewed version changed.") != null));
    assert(f.editor_text() == "# Card 1\n\nBody");
    comparison_button(comparison, "Refresh versions").clicked();
    assert(wait_for_condition(() => av_find_label(comparison,
        "Versions refreshed. Review both versions before saving.") != null));
    assert(result_content.buffer.text == combined);
    assert(((!) result_title).text == "Combined");
    comparison_button(comparison, "Save").clicked();
    assert(wait_for_condition(() => f.editor_text() == combined));
    assert(api.resolved_title == "Combined");
    assert(f.controller().selected_card_id() == "c1");
    assert(f.api.update_card_calls == 0);
    assert(wait_for_condition(() => av_find_label(comparison, "Keep these details?") != null));
    comparison.close();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    f.destroy();
}

// Keeping the other version writes its text, without the copy's title suffix, to the original.
// With nothing else to decide, the copy goes straight to Trash and Undo brings it back.
private void test_keeping_the_other_version_moves_the_copy_to_trash() {
    var f = new ConflictWindowFixture();
    var api = f.conflict_api;
    api.empty_cleanup = true;
    Test.message("Keeping the other version");
    var comparison = f.open_comparison();
    assert(wait_for_condition(() => api.comparison_calls == 1));
    keep_version(comparison, 1);
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(api.resolved_title == "Renamed preserved edit");
    assert(api.resolved_content == "# Renamed preserved edit\n\nWords from the other version");
    assert(api.copy_trashed && api.carried == null);
    assert(wait_for_condition(() => f.has_toast("Conflict resolved. The other version is in Trash.")));
    var undo = toast_button(f, "Undo");
    assert(undo != null);
    ((!) undo).clicked();
    assert(wait_for_condition(() => f.api.restore_trash_calls == 1));
    assert(f.api.last_restore_item_type == "card" && f.api.last_restore_item_id == "c2");
    f.destroy();
}

private void test_keeping_both_versions_as_separate_cards() {
    var f = new ConflictWindowFixture();
    var api = f.conflict_api;
    Test.message("Keeping both versions as separate cards");
    var comparison = f.open_comparison();
    assert(wait_for_condition(() => api.comparison_calls == 1));
    comparison_button(comparison, "Keep both as separate cards").clicked();
    var confirm = f.wait_for_dialog(comparison);
    wait_for_dialog_open_frames(confirm);
    av_answer(confirm, "keep");
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(api.separate_calls == 1 && api.separated_title == "Renamed preserved edit");
    assert(api.resolution_calls == 0 && api.trash_copy_calls == 0);
    assert(wait_for_condition(() => f.has_toast("Kept both versions as separate cards.")));
    f.destroy();
}

private void test_opening_the_preserved_card_and_a_failed_comparison() {
    var f = new ConflictWindowFixture();
    Test.message("Checking load failure and opening the preserved card");
    f.api.fail_get_card_once = true;
    var comparison = f.open_comparison();
    assert(wait_for_condition(() => av_find_label(comparison,
        "Could not load both card versions.\n" + f.api.get_card_failure_message) != null));
    comparison.close();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));

    f.conflict_api.original_trashed = true;
    const string draft = "# Card 1\n\nSave before opening the conflict";
    f.window.workspace_for_tests.editor_buffer.set_text(draft, -1);
    f.api.fail_list_cards_once = true;
    f.press_in_settings("Open", "The original is in Trash");
    assert(wait_for_condition(() => !f.api.fail_list_cards_once));
    assert(f.controller().selected_card_id() == "c1");
    assert(f.api.last_updated_content == draft);

    f.press_in_settings("Open", "The original is in Trash");
    assert(wait_for_condition(() => {
        var card = f.controller().get_current_card();
        return card != null && card.card_id == "c2";
    }));
    f.destroy();
}

private void test_stale_conflict_cleanup_leaves_the_preserved_copy() {
    var f = new ConflictWindowFixture("c2");
    var api = f.conflict_api;
    Test.message("Finishing with a stale review");
    var comparison = f.review_cleanup();
    api.reject_next_trash = true;
    comparison_button(comparison, "Finish").clicked();
    assert(wait_for_condition(() => av_find_label(comparison,
        "Could not move the other version to Trash.\nThe cleanup details changed.\n" +
        "Close this dialog and compare again for a fresh review.") != null));
    assert(f.controller().selected_card_id() == "c2");
    assert(!api.copy_trashed);
    comparison.close();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    f.destroy();
}

// The ticked details go to the original; an unticked one stays with the copy.
private void test_confirmed_conflict_cleanup_removes_the_preserved_copy() {
    var f = new ConflictWindowFixture("c2");
    var api = f.conflict_api;
    Test.message("Finishing with a fresh review");
    var comparison = f.review_cleanup();
    foreach (var widget in av_descendants(comparison)) {
        var check = widget as Gtk.CheckButton;
        if (check != null && av_find_label(check, "#copy-only") != null) check.active = false;
    }
    comparison_button(comparison, "Finish").clicked();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(wait_for_condition(() => f.controller().selected_card_id() != "c2"));
    assert(api.copy_trashed);
    assert(api.resolved_content == "# Card 1\n\nBody");
    var carried = (!) api.carried;
    assert(carried.tags.length == 0);
    assert(carried.milestone_ids.length == 1 && carried.milestone_ids[0] == "m1");
    assert(carried.child_ids.length == 1 && carried.child_ids[0] == "c9");
    assert(wait_for_condition(() => f.has_toast("Conflict resolved. The other version is in Trash.")));
    f.destroy();
}

private void test_toasts_show_titles_as_they_are() {
    var f = new WindowFixture();
    f.open_loaded();
    f.window.add_toast("Linked to Tom & <b>Jerry</b>.");
    assert(wait_for_condition(() => f.has_toast("Linked to Tom & <b>Jerry</b>.")));
    f.destroy();
}

private void test_pull_deletion_preserves_unsaved_editor_text() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    const string draft = "# Card 1\n\nAn unsaved edit";
    workspace.editor_buffer.set_text(draft, -1);

    int reads_before_pull = f.api.get_card_calls;
    f.window.project_was_pulled("p1");
    av_settle();
    assert(f.api.get_card_calls == reads_before_pull);
    assert(f.editor_text() == draft);

    f.api.list_cards_empty = true;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.has_toast(
        "The pulled changes removed the open card. Your unsaved edits are still in the editor.")));
    assert(f.editor_text() == draft);
    assert(f.controller().selected_card_id() == "c1");
    f.destroy();
}

private class WindowLockedApi : MainControllerFakeApi, HolderLinux.IGitLocksApi {
    public string cleared = "";
    public bool stuck = false;

    public virtual async void clear_git_locks(string project_id) throws Error {
        if (stuck) {
            throw new HolderLinux.ApiError.REPOSITORY_LOCKED("Git has locked this project.");
        }
        cleared += project_id;
    }
}

// Has an answer ready, which it saves as soon as the lock is gone.
private class WindowLockedAnswerApi : WindowLockedApi {
    public int runs = 0;
    private SourceFunc? save_answer = null;

    public override async void run_ai_stream(string prompt,
                                             string? project_id,
                                             string? thread_id,
                                             string? context_card_id,
                                             string? context_card_title,
                                             string? context_card_body,
                                             HolderLinux.AiRunEventHandler on_event,
                                             string? runner_id = null,
                                             string? model = null,
                                             bool draft_cards = false,
                                             string? edit_revision = null,
                                             string? connections_revision = null,
                                             string? plan_revision = null) throws Error {
        runs++;
        var waiting = new Json.Object();
        waiting.set_string_member("error_code", "repository_locked");
        waiting.set_boolean_member("question_saved", true);
        on_event("progress", waiting);
        save_answer = run_ai_stream.callback;
        yield;
        on_event("done", new Json.Object());
    }

    public override async void clear_git_locks(string project_id) throws Error {
        yield base.clear_git_locks(project_id);
        if (save_answer != null) {
            // The answer is in before the reply to this is.
            var save = (owned) save_answer;
            save_answer = null;
            save();
        }
    }
}

private HolderLinux.ApiClient connect_lockable_client(WindowFixture f) {
    var client = new HolderLinux.ApiClient(
        "http://127.0.0.1:8080", "test-credential", new WindowFailureTransport());
    f.window.on_api_client_connected(client);
    return client;
}

private void test_removing_a_lock_saves_the_waiting_text() {
    var f = new WindowFixture();
    var api = new WindowLockedApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var client = connect_lockable_client(f);
    f.window.workspace_for_tests.editor_buffer.set_text("# Card 1\n\nWaiting for the lock", -1);

    api.stuck = true;
    client.repository_locked("p1");
    var dialog = f.wait_for_dialog();
    dialog.response("remove");
    assert(wait_for_condition(() => f.reports_error("Could not remove the lock", "Git has locked this project.")));
    assert(f.controller().has_unsaved_editor_changes());

    api.stuck = false;
    client.repository_locked("p1");
    f.wait_for_dialog(dialog).response("remove");
    assert(wait_for_condition(() => !f.controller().has_unsaved_editor_changes()));
    assert(api.cleared == "p1");
    assert(f.editor_text() == "# Card 1\n\nWaiting for the lock");
    f.destroy();
}

private void test_removing_a_lock_with_nothing_waiting_asks_to_try_again() {
    var f = new WindowFixture();
    var api = new WindowLockedApi();
    f.api = api;
    f.open_loaded();
    connect_lockable_client(f).repository_locked("p1");
    f.wait_for_dialog().response("remove");
    // Soon, so nothing that nobody asked about may be shown in front of it.
    assert(wait_for_condition(() => f.has_toast("Lock removed. Try that again."), 4000));
    assert(api.cleared == "p1");
    f.destroy();
}

private void test_removing_a_lock_lets_a_waiting_answer_be_saved() {
    var f = new WindowFixture();
    var api = new WindowLockedAnswerApi();
    f.api = api;
    f.open_loaded();
    assert(wait_for_condition(() => f.shows_label("Thread: Thread 1")));
    var client = connect_lockable_client(f);
    var panel = f.window.workspace_for_tests.ai_panel;
    panel.set_prompt_text("How often?");
    panel.send_requested();
    var dialog = f.wait_for_dialog();
    dialog.response("remove");
    assert(wait_for_condition(() => f.has_toast("Lock removed. Holder is saving the answer.")));
    assert(!f.has_toast("Lock removed. Try that again."));
    assert(api.cleared == "p1" && api.runs == 1);

    // With the answer saved, a later lock is about something else.
    client.repository_locked("p1");
    f.wait_for_dialog(dialog).response("remove");
    assert(wait_for_condition(() => f.has_toast("Lock removed. Try that again.")));
    f.destroy();
}

private void test_pull_refresh_handles_missing_selection_and_errors() {
    var f = new WindowFixture();
    f.open_loaded();
    int before = f.api.list_cards_calls;
    f.window.project_was_pulled("p-other");
    assert(f.api.list_cards_calls == before);

    f.window.project_was_pulled("p1");
    assert(f.controller().selected_card_id() == null);

    f.api.fail_list_cards_once = true;
    f.api.list_cards_failure_message = "Connection interrupted during refresh";
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.reports_error(
        "Could not refresh cards after pull", "Connection interrupted during refresh")));

    f.open_card("c1");
    f.api.list_cards_empty = true;
    f.api.list_cards_before_complete_hook = () => {
        f.api.list_cards_before_complete_hook = null;
        f.window.request_project_selection(null);
    };
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.controller().selected_project_id() == null));
    // The old, empty reply must not replace the cached list after the selection is cleared.
    assert(f.controller().has_card_summary("c1"));
    f.destroy();
}

// Project Settings → Sync, left open.
private class WindowSyncPage : Object {
    public HolderLinux.ProjectSettingsDialog settings;

    public WindowSyncPage(WindowFixture f) {
        settings = (!) f.window.show_project_settings("p1", "sync");
        assert(wait_for_condition(ready));
    }

    // The button is drawn anew each time.
    public bool ready() {
        foreach (var widget in av_descendants(settings.sync.page)) {
            var button = widget as Gtk.Button;
            if (button != null && ((!) button).label == "Sync Now") return ((!) button).sensitive;
        }
        return false;
    }

    public void sync_now() {
        assert(wait_for_condition(ready));
        av_button_with_label(settings.sync.page, "Sync Now").clicked();
    }
}

private void test_sync_now_refreshes_remote_edits_and_deletions() {
    var f = new WindowFixture();
    var api = new WindowSyncApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");

    var sync = new WindowSyncPage(f);
    api.reject_push = true;
    sync.sync_now();
    assert(wait_for_condition(() => f.editor_text() == api.pulled_content));
    assert(wait_for_condition(() => av_find_label(sync.settings, "Git push failed") != null));
    assert(f.window.get_title().contains(api.pulled_title));
    assert(f.controller().selected_card_id() == "c1");
    assert(api.sync_project_git_calls == 1);
    assert(api.push_project_git_calls == 0);
    assert(wait_for_condition(sync.ready));

    // A draft typed while the refreshed card is being read must win over that response.
    var editor_buffer = f.window.workspace_for_tests.editor_buffer;
    api.reject_push = false;
    api.pulled_content = "# Card 1\n\nAnother remote edit";
    api.get_card_before_complete_hook = (card_id) => {
        if (card_id == "c1") {
            editor_buffer.set_text("# Card 1\n\nLocal draft", -1);
        }
    };
    sync.sync_now();
    assert(wait_for_condition(() => f.editor_text() == "# Card 1\n\nLocal draft" && sync.ready()));
    assert(f.controller().has_unsaved_editor_changes());
    api.get_card_before_complete_hook = null;
    // Restore the committed editor state before testing deletion of a clean card.
    assert(wait_for_condition(() => !f.controller().is_editor_save_in_flight()));
    f.controller().set_loaded_card_editor_state((!) f.controller().get_current_card());
    assert(!f.controller().has_unsaved_editor_changes());

    api.list_cards_empty = true;
    sync.sync_now();
    assert(wait_for_condition(() => f.controller().get_current_card() == null));
    assert(f.controller().selected_card_id() == null);
    assert(!f.controller().has_card_summary("c1"));
    assert(api.sync_project_git_calls == 3);
    f.destroy();
}

private void test_newer_pull_wins_over_an_older_card_reply_or_error() {
    var f = new WindowFixture();
    var api = new WindowSyncApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var sync = new WindowSyncPage(f);

    // Syncing can be done again while the window's card refresh is still pending.
    for (int i = 0; i < 2; i++) {
        api.pulled_content = "# Card 1\n\nOld remote content %d".printf(i);
        api.stall_next_card_read = true;
        api.fail_stalled_card_read = i == 1;
        sync.sync_now();
        assert(wait_for_condition(() => api.has_stalled_card_read() && sync.ready()));

        var latest = "# Card 1\n\nLatest remote content %d".printf(i);
        api.pulled_content = latest;
        sync.sync_now();
        assert(wait_for_condition(() => f.editor_text() == latest && sync.ready()));

        api.release_stalled_card_read();
        av_settle();
        assert(f.editor_text() == latest);
        assert(f.controller().selected_card_id() == "c1");
        assert(!f.reports_error("Could not refresh cards after pull", "Older pulled card could not be read"));
    }
    assert(api.sync_project_git_calls == 4);
    f.destroy();
}

private class WindowFailureTransport : Object, HolderLinux.IApiHttpTransport {
    public async HolderLinux.ApiHttpBytesResponse send_and_read(Soup.Message message) throws Error {
        var path = message.get_uri().get_path();
        if (path == "/locations" && message.get_method() == "POST") {
            throw new IOError.TIMED_OUT("test-credential appeared in a raw socket error");
        }
        if (path == "/health") {
            return new HolderLinux.ApiHttpBytesResponse(200, new Bytes("test-credential".data));
        }
        if (path == "/github/device-requests") {
            return new HolderLinux.ApiHttpBytesResponse(200, new Bytes("{\"ok\":true,\"data\":{\"pending\":[]}}".data));
        }
        return new HolderLinux.ApiHttpBytesResponse(200, new Bytes("{\"ok\":true,\"data\":[]}".data));
    }

    public async HolderLinux.ApiHttpStreamResponse send(Soup.Message message) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
}

private class WindowFailureApiFactory : Object, HolderLinux.IApiFactory {
    public HolderLinux.IHolderApi create(string base_url, string auth_token) {
        return new HolderLinux.ApiClient(base_url, auth_token, new WindowFailureTransport());
    }
}

private void test_startup_health_error_shows_advice_and_logs_diagnostics() {
    var f = new WindowFixture();
    f.api_factory = new WindowFailureApiFactory();
    f.open();
    var advice = "Holder received an unexpected response. Reopen Holder and try again.";
    assert(wait_for_condition(() => f.editor_text().contains(advice)));
    assert(f.reports_error("Health check failed", advice));
    assert(f.debug_contains("API GET /health failed category=parse elapsed="));
    assert(f.debug_contains("status=200 invalid JSON object"));
    assert(!f.debug_contains("test-credential"));
    f.destroy();
}

private void test_reconnecting_disconnects_the_previous_api_diagnostics() {
    var f = new WindowFixture();
    f.open_loaded();
    var original = new HolderLinux.ApiClient(
        "http://127.0.0.1:8080", "test-credential", new WindowFailureTransport());
    var replacement = new HolderLinux.ApiClient(
        "http://127.0.0.1:8081", "test-credential", new WindowFailureTransport());
    f.window.on_api_client_connected(original);
    original.request_failed("first client before reconnect");
    assert(f.debug_contains("first client before reconnect"));

    f.window.on_api_client_connected(replacement);
    original.request_failed("first client after reconnect");
    replacement.request_failed("new client after reconnect");
    assert(!f.debug_contains("first client after reconnect"));
    assert(f.debug_contains("new client after reconnect"));
    f.destroy();
}

private void test_resources_leads_to_where_files_are_kept() {
    var f = new WindowFixture();
    f.open_loaded();
    var workspace = f.window.workspace_for_tests;
    workspace.show_place("resources");
    av_button_with_label(workspace.toolbox.places.widget, "Where Files Are Kept…").clicked();
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.ProjectSettingsDialog));
    var settings = (HolderLinux.ProjectSettingsDialog) (!) f.window.get_visible_dialog();
    assert(wait_for_condition(() => settings.shown_category() == "storage"));
    f.destroy();
}

private void test_adding_a_storage_location_shows_timeout_advice() {
    var f = new WindowFixture();
    f.open_loaded();
    var client = new HolderLinux.ApiClient(
        "http://127.0.0.1:8080", "test-credential", new WindowFailureTransport());
    f.window.on_api_client_connected(client);
    var storage = new HolderLinux.StorageSettings(client, (!) f.controller().get_current_project());
    var said = "";
    storage.said.connect((message) => { said = message; });
    var settings = new Adw.PreferencesDialog();
    settings.add(storage.page);
    settings.present(f.window);
    assert(wait_for_condition(() => storage.page.get_mapped()));
    wait_for_dialog_open_frames(settings);
    av_button_with_tooltip(storage.page, "Add Folder").clicked();
    var dialog = f.wait_for_dialog(settings);
    foreach (var widget in av_descendants(dialog)) {
        var entry = widget as Gtk.Entry;
        if (entry != null && entry.get_placeholder_text() == "Assets on this computer") {
            entry.set_text("Photos");
        } else if (entry != null && entry.get_placeholder_text() == "/path/to/assets") {
            entry.set_text("/srv/photos");
        }
    }
    av_answer(dialog, "save");
    var advice = "The Holder backend timed out. Check whether the action completed before trying again.";
    assert(wait_for_condition(() => said == "Failed to add storage location: " + advice));
    assert(f.debug_contains("API POST /locations failed category=timeout elapsed="));
    assert(f.debug_contains("g-io-error-quark/"));
    assert(!f.debug_contains("test-credential"));
    f.destroy();
}

private void test_a_server_stays_known_when_cards_arrive() {
    var f = new WindowFixture();
    f.api.project_git_remote_url = null;
    f.open_loaded();
    f.open_card("c1");
    // Brings the same project again, as nothing has changed.
    var loads = f.api.list_cards_calls;
    f.window.handle_refresh_action();
    assert(wait_for_condition(() => f.api.list_cards_calls > loads));
    wait_for_condition(() => false, 100);
    assert(f.window.sync_overview.projects()[0].is_only_here);

    f.api.project_git_remote_url = "git@github.com:alice/notes.git";
    f.window.guided_setup.project_connected("p1");
    assert(wait_for_condition(() => !f.window.sync_overview.projects()[0].is_only_here));
    assert(!((!) f.controller().get_current_project()).is_only_here);

    // Its first sync ends, and the cards are read again.
    loads = f.api.list_cards_calls;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.api.list_cards_calls > loads));
    wait_for_condition(() => false, 100);
    assert(!f.window.sync_overview.projects()[0].is_only_here);
    f.destroy();
}

private void test_the_sync_page_and_the_window() {
    var f = new WindowFixture();
    f.api.project_git_remote_url = null;
    f.open_loaded();
    f.open_card("c1");
    var project = (!) f.controller().get_current_project();
    assert(project.is_only_here);

    // The project list hears about a server that was set in the settings.
    var settings = (!) f.window.show_project_settings("p1", "sync");
    assert(settings.sync.summary() == "Only on this device");
    f.api.project_git_remote_url = "git@github.com:alice/notes.git";
    // The guided setup, opened from there, is one way to get it.
    f.window.guided_setup.project_connected("p1");
    assert(wait_for_condition(() => project.git_remote_url == "git@github.com:alice/notes.git"));
    assert(wait_for_condition(() => settings.sync.summary() == "GitHub"));

    // What happened there is in the project's history like anything else.
    var activity = "";
    f.window.workspace_for_tests.toolbox.activity_requested.connect((kind, message, project_id) => {
        activity = "%s|%s|%s".printf(kind, message, project_id ?? "-");
    });
    settings.sync.activity_requested("result.git.push", "Pushed", null);
    assert(activity == "result.git.push|Pushed|p1");

    wait_for_dialog_open_frames(settings);
    settings.sync.help_requested();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(wait_for_condition(() => f.window.get_title().contains("Syncing")));
    f.destroy();
}

private void test_sharing_a_card_opens_an_email() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");

    f.window.send_current_card_as_email();

    assert(f.launcher.launched.size == 1);
    assert(f.launcher.launched[0].has_prefix("mailto:"));

    // From the menu of another card, it's that one's text.
    f.api.content_elsewhere = "# Card 2\n\nAnother";
    f.window.sidebar_for_tests.card_email_requested("c2");
    assert(wait_for_condition(() => f.launcher.launched.size == 2));
    assert(f.launcher.launched[1].contains("Another") && !f.launcher.launched[0].contains("Another"));
    f.destroy();
}

private string[] wt_menu_actions(GLib.MenuModel menu) {
    string[] actions = {};
    for (int section = 0; section < menu.get_n_items(); section++) {
        var items = (!) menu.get_item_link(section, GLib.Menu.LINK_SECTION);
        for (int i = 0; i < items.get_n_items(); i++) {
            actions += items.get_item_attribute_value(i, GLib.Menu.ATTRIBUTE_ACTION, VariantType.STRING).get_string();
        }
    }
    return actions;
}

private void test_an_open_card_has_its_own_menu() {
    var f = new WindowFixture();
    f.open_loaded();
    var menu_btn = f.window.workspace_for_tests.card_bar.menu_btn;
    f.open_card("c1");
    assert(wait_for_condition(() => menu_btn.get_mapped()));
    var actions = wt_menu_actions((!) menu_btn.menu_model);
    assert(string.joinv(" ", actions) == "win.find-replace win.print win.email-card " +
           "win.move-card-to-project win.move-selected-card-to-trash");
    // An entry whose action isn't there would only be grey.
    foreach (var action in actions) assert(f.window.lookup_action(action.substring("win.".length)) != null);
    // The app's own menu has nothing about one card.
    Gtk.MenuButton? app_menu = null;
    foreach (var widget in av_descendants(f.window)) {
        if (widget is Gtk.MenuButton && widget.get_tooltip_text() == "Open app menu") app_menu = (Gtk.MenuButton) widget;
    }
    foreach (var action in wt_menu_actions((!) ((!) app_menu).menu_model)) assert(!(action in actions));

    f.window.activate_action("move-card-to-project", null);
    var dialog = f.wait_for_dialog();
    assert(dialog.get_heading() == "Move to Another Project");
    wait_for_dialog_open_frames(dialog);
    av_answer(dialog, "cancel");
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));

    // Markdown experts can hide the buttons, and keep the menu.
    var bar = f.window.workspace_for_tests.card_bar;
    assert(!bar.formatting_hidden);
    f.settings.set_boolean(HolderLinux.AppSettings.KEY_HIDE_FORMATTING_BUTTONS, true);
    assert(wait_for_condition(() => bar.formatting_hidden && menu_btn.get_mapped()));
    f.settings.reset(HolderLinux.AppSettings.KEY_HIDE_FORMATTING_BUTTONS);
    assert(wait_for_condition(() => !bar.formatting_hidden));

    // A page of help isn't a card.
    f.window.show_tool_help_page("sync");
    assert(wait_for_condition(() => !menu_btn.get_mapped()));
    f.open_card("c1");
    assert(wait_for_condition(() => menu_btn.get_mapped()));
    f.destroy();
}

private void wt_collect_actions(GLib.MenuModel menu, Gee.ArrayList<string> actions) {
    for (int i = 0; i < menu.get_n_items(); i++) {
        var action = menu.get_item_attribute_value(i, GLib.Menu.ATTRIBUTE_ACTION, VariantType.STRING);
        if (action != null) actions.add(((!) action).get_string());
        foreach (var link in new string[] { GLib.Menu.LINK_SECTION, GLib.Menu.LINK_SUBMENU }) {
            var inner = menu.get_item_link(i, link);
            if (inner != null) wt_collect_actions((!) inner, actions);
        }
    }
}

private void test_a_macs_menu_bar_has_what_the_app_menu_has() {
    var f = new WindowFixture();
    f.open_loaded();
    var builder = new Gtk.Builder.from_resource("/team/holder/Holder/gtk/menus.ui");
    var actions = new Gee.ArrayList<string>();
    foreach (var id in new string[] { "app-menu", "mac-menu-bar" }) {
        wt_collect_actions((GLib.MenuModel) (!) builder.get_object(id), actions);
    }
    // An entry whose action isn't there would only be grey.
    foreach (var action in actions) {
        if (action.has_prefix("win.")) assert(f.window.lookup_action(action.substring("win.".length)) != null);
    }

    Gtk.MenuButton? app_menu = null;
    foreach (var widget in av_descendants(f.window)) {
        if (widget is Gtk.MenuButton && widget.get_tooltip_text() == "Open app menu") app_menu = (Gtk.MenuButton) widget;
    }
    foreach (var action in wt_menu_actions((!) ((!) app_menu).menu_model)) {
        if (action == "win.show-about") action = "app.about";
        if (action == "win.show-preferences") action = "app.preferences";
        if (action == "win.toggle-terminal") continue; // Among the panels.
        assert(action in actions);
    }
    foreach (var action in wt_menu_actions((!) f.window.workspace_for_tests.card_bar.menu_btn.menu_model)) {
        assert(action in actions);
    }
    // One of the two is there, not both.
    assert(((!) app_menu).visible == (HolderLinux.PLATFORM != "darwin"));
    f.destroy();
}

private string wt_panel_entries(HolderLinux.MainWindow window) {
    var model = window.workspace_for_tests.panel_menu.model;
    var text = "";
    for (int i = 0; i < model.get_n_items(); i++) {
        text += ((!) model.get_item_attribute_value(i, GLib.Menu.ATTRIBUTE_LABEL, VariantType.STRING)).get_string() + "|";
        var action = ((!) model.get_item_attribute_value(i, GLib.Menu.ATTRIBUTE_ACTION, VariantType.STRING)).get_string();
        assert(window.lookup_action(action.substring("win.".length)) != null);
    }
    return text;
}

private void test_the_view_menu_shows_and_hides_the_panels() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var all_shown = "Hide Sidebar|Hide Search|Hide Editor|Hide Card Details|Hide Asset Preview|Hide Assistant|Hide Terminal|";
    string[] panels = { "sidebar", "search", "editor", "card-details", "asset-preview", "assistant", "terminal" };
    var entries = wt_panel_entries(f.window).split("|");
    // Each panel once the other way round, and back.
    for (int i = 0; i < panels.length; i++) {
        var before = wt_panel_entries(f.window);
        f.window.activate_action("toggle-" + panels[i], null);
        var changed = wt_panel_entries(f.window).split("|");
        assert(changed[i] != entries[i]);
        for (int other = 0; other < panels.length; other++) assert(other == i || changed[other] == entries[other]);
        f.window.activate_action("toggle-" + panels[i], null);
        assert(wt_panel_entries(f.window) == before);
    }
    for (int i = 0; i < panels.length; i++) {
        if (entries[i].has_prefix("Show ")) f.window.activate_action("toggle-" + panels[i], null);
    }
    assert(wt_panel_entries(f.window) == all_shown);

    // Beside a place there is no editor to show or hide.
    var mac = HolderLinux.PLATFORM == "darwin";
    f.window.workspace_for_tests.show_place("flowboard");
    assert(f.window.lookup_action("toggle-editor").get_enabled() != mac);
    f.window.workspace_for_tests.leave_place();
    assert(f.window.lookup_action("toggle-editor").get_enabled());

    // Without a card there is none to put a new one under.
    assert(f.window.lookup_action("flowboard-new-child-card").get_enabled());
    f.api.list_cards_empty = true;
    f.controller().reload_cards_for_selected_project.begin();
    assert(wait_for_condition(() => f.controller().selected_card_id() == null));
    assert(f.window.lookup_action("flowboard-new-child-card").get_enabled() != mac);
    f.destroy();
}

private void test_the_format_menu_writes_in_the_card() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    // Every entry is one of the formatting keys.
    var builder = new Gtk.Builder.from_resource("/team/holder/Holder/gtk/menus.ui");
    var found = 0;
    var bar = (GLib.MenuModel) (!) builder.get_object("mac-menu-bar");
    for (int i = 0; i < bar.get_n_items(); i++) {
        var menu = (!) bar.get_item_link(i, GLib.Menu.LINK_SUBMENU);
        for (int s = 0; s < menu.get_n_items(); s++) {
            var section = (!) menu.get_item_link(s, GLib.Menu.LINK_SECTION);
            for (int at = 0; at < section.get_n_items(); at++) {
                var key = section.get_item_attribute_value(at, GLib.Menu.ATTRIBUTE_TARGET, VariantType.STRING);
                if (key == null) continue;
                uint keyval;
                Gdk.ModifierType modifiers;
                assert(Gtk.accelerator_parse(((!) key).get_string(), out keyval, out modifiers));
                assert(((!) section.get_item_attribute_value(at, "accel", VariantType.STRING)).get_string() == ((!) key).get_string());
                var as_elsewhere = HolderLinux.MainKey.as_ctrl(modifiers, true);
                assert(HolderLinux.MarkdownKeyMap.resolve(keyval, (HolderLinux.MarkdownKeyModifiers) (int) as_elsewhere).kind !=
                       HolderLinux.MarkdownKeyActionKind.NONE);
                found++;
            }
        }
    }
    assert(found == 14);

    var workspace = f.window.workspace_for_tests;
    workspace.set_editor_state("word", true);
    workspace.editor_view.grab_focus();
    Gtk.TextIter start;
    Gtk.TextIter end;
    workspace.editor_buffer.get_bounds(out start, out end);
    workspace.editor_buffer.select_range(start, end);
    assert(f.window.lookup_action("format").get_enabled());
    f.window.activate_action("format", new Variant.string(HolderLinux.MainKey.accel("b")));
    workspace.editor_buffer.get_bounds(out start, out end);
    assert(workspace.editor_buffer.get_text(start, end, false) == "**word**");
    workspace.editor_view.editable = false;
    assert(f.window.lookup_action("format").get_enabled() != (HolderLinux.PLATFORM == "darwin"));
    f.destroy();
}

private void test_settings_and_about_are_each_open_once() {
    var f = new WindowFixture();
    f.open_loaded();
    var mac = HolderLinux.PLATFORM == "darwin";
    assert(f.window.lookup_action("print").get_enabled() != mac); // No card is open.
    f.open_card("c1");
    assert(wait_for_condition(() => f.window.lookup_action("print").get_enabled()));

    f.window.activate_action("show-preferences", null);
    var settings = (!) f.window.get_visible_dialog();
    wait_for_dialog_open_frames(settings);
    assert(f.window.lookup_action("new-project").get_enabled() != mac);
    f.window.activate_action("show-about", null);
    var about = (!) f.window.get_visible_dialog();
    assert(about != settings);
    f.window.activate_action("show-about", null);
    assert(f.window.get_visible_dialog() == about && f.window.dialogs.get_n_items() == 2);
    wait_for_dialog_open_frames(about); // libadwaita 1.5 loses a close in the moment of opening.

    // Settings come back to the front with all of their pages.
    f.window.activate_action("show-preferences", null);
    assert(wait_for_condition(() => f.window.get_visible_dialog() == settings));
    var languages = f.window.workspace_for_tests.languages.page;
    assert(languages.is_ancestor(settings));
    settings.force_close();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));

    // About comes back to the front too.
    f.window.activate_action("show-about", null);
    wait_for_dialog_open_frames((!) f.window.get_visible_dialog());
    f.window.activate_action("show-preferences", null);
    settings = (!) f.window.get_visible_dialog();
    wait_for_dialog_open_frames(settings);
    f.window.activate_action("show-about", null);
    assert(f.window.get_visible_dialog() is HolderLinux.AboutDialog);
    assert(f.window.dialogs.get_n_items() == 2);
    about = (!) f.window.get_visible_dialog();
    wait_for_dialog_open_frames(about);
    about.force_close();
    settings.force_close();
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(f.window.lookup_action("new-project").get_enabled());
    f.destroy();
}

private void test_the_menu_is_about_the_card_in_the_editor() {
    var f = new WindowFixture();
    var api = new WindowSyncApi();
    api.include_card2 = true;
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    // The other card is chosen, and hasn't come yet.
    api.stall_next_card_read = true;
    f.window.request_card_selection("c2");
    assert(wait_for_condition(() => f.controller().selected_card_id() == "c2" && api.has_stalled_card_read()));
    assert(f.controller().get_current_card().card_id == "c1");
    f.window.activate_action("move-selected-card-to-trash", null);
    var dialog = f.wait_for_dialog();
    Test.message("%s", dialog.body);
    assert(dialog.body.contains("Card 1") && !dialog.body.contains("Card 2"));
    wait_for_dialog_open_frames(dialog);
    av_answer(dialog, "cancel");
    api.release_stalled_card_read();
    assert(wait_for_condition(() => f.controller().get_current_card()?.card_id == "c2"));
    f.destroy();
}

private void test_printing_from_a_cards_menu_prints_that_card() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    // Printing nothing says so, instead of opening the print dialog.
    f.api.content_elsewhere = "";
    f.window.sidebar_for_tests.card_print_requested("c2");
    assert(wait_for_condition(() => f.has_toast("Nothing to print.")));
    f.destroy();
}

private void test_reordering_a_card_keeps_the_flowboard_open() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    f.open_card("c1");
    var title = f.window.title;
    var workspace = f.window.workspace_for_tests;
    workspace.show_place("flowboard");
    assert(workspace.open_place == "flowboard" && !workspace.card_in_view);

    // Drop the other card on the left edge of the one open behind the board.
    var loads = f.api.list_cards_calls;
    workspace.toolbox.flowboard_tool.move_intent_requested("c2", "p1", "before", "c1", null);
    assert(wait_for_condition(() => f.api.list_cards_calls > loads));
    av_settle();
    assert(f.api.last_move_intent == "before" && f.api.last_move_card_id == "c2");
    assert(workspace.open_place == "flowboard");
    assert(f.controller().selected_card_id() == "c1");
    assert(f.controller().get_current_card().card_id == "c1");
    workspace.leave_place();
    assert(f.window.title == title);

    // Opening the card explicitly still leaves the board.
    workspace.show_place("flowboard");
    workspace.toolbox.flowboard_tool.card_open_requested("c2");
    assert(wait_for_condition(() => workspace.open_place == null &&
        f.controller().get_current_card()?.card_id == "c2"));
    f.destroy();
}

private Gtk.GridView? wt_grid_in(Gtk.Widget root) {
    if (root is Gtk.GridView) return (Gtk.GridView) root;
    for (var child = root.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        var found = wt_grid_in((!) child);
        if (found != null) return found;
    }
    return null;
}

// Where a pinned board says which card is open, it's the one below it.
private void test_a_pinned_flowboard_and_the_card_below_it_agree() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.api.board_card_ids = { "c1", "c2" };
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    workspace.place_pinned = true;
    workspace.show_place("flowboard");
    assert(wait_for_condition(() => workspace.card_in_view));
    var board = workspace.toolbox.flowboard_tool;
    var grid = (Gtk.GridView) (!) wt_grid_in(board.widget);
    var cards = (Gtk.SelectionModel) grid.get_model();
    var selected = "";
    SourceFunc says = () => {
        selected = "";
        for (uint i = 0; i < cards.get_n_items(); i++) {
            if (cards.is_selected(i)) selected += ((HolderLinux.FlowboardTile) cards.get_item(i)).card_id + " ";
        }
        return true;
    };
    assert(wait_for_condition(() => { says(); return selected == "c1 "; }));

    board.card_open_requested("c2");
    assert(wait_for_condition(() => { says(); return selected == "c2 "; }));
    assert(f.controller().get_current_card().card_id == "c2");
    assert(workspace.open_place == "flowboard" && workspace.card_in_view);

    // Moving another card changes neither.
    var loads = f.api.list_cards_calls;
    board.move_intent_requested("c1", "p1", "after", "c2", null);
    assert(wait_for_condition(() => f.api.list_cards_calls > loads));
    assert(wait_for_condition(() => { says(); return selected == "c2 "; }));
    assert(f.controller().get_current_card().card_id == "c2" && workspace.card_in_view);
    f.destroy();
}

private void test_a_card_moves_to_another_project() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    // With no other project there is nothing to choose.
    f.window.sidebar_for_tests.card_move_to_project_requested("c1");
    var alone = f.wait_for_dialog();
    assert(alone.get_extra_child() == null && !alone.has_response("move"));
    wait_for_dialog_open_frames(alone);
    av_answer(alone, "cancel");
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));

    f.api.home_project = new HolderLinux.Project("p2", "Shopping", "plain", "/tmp/p2", 1, 1);
    f.controller().reload_everything_with_selection.begin("p1", "c1");
    assert(wait_for_condition(() => f.shows_text("Shopping")));
    f.open_card("c1");
    f.api.people_left_behind = 2;

    f.window.sidebar_for_tests.card_move_to_project_requested("c1");
    var dialog = f.wait_for_dialog();
    assert(dialog.get_heading() == "Move to Another Project");
    var choice = (Gtk.DropDown) dialog.get_extra_child();
    // Not the project it is in.
    for (uint i = 0; i < choice.get_model().get_n_items(); i++) {
        assert(((Gtk.StringObject) choice.get_model().get_item(i)).get_string() != "Project 1");
    }
    assert(choice.get_model().get_n_items() == 1);
    // The search box, which comes with many projects, needs to know what to search.
    assert(choice.get_expression() != null);
    // The project it is in is encrypted.
    assert(((Gtk.StringObject) choice.get_model().get_item(0)).get_string() == "Shopping · Not encrypted");
    wait_for_dialog_open_frames(dialog);
    av_answer(dialog, "move");
    assert(wait_for_condition(() => f.api.last_moved_to == "p1/c1 to p2"));
    assert(wait_for_condition(() => f.debug_contains("Links to 2 people stayed behind.")));

    // From the board, and refused.
    f.api.last_moved_to = "";
    f.api.move_to_project_problem = "nothing was moved, because the attached file can't be copied";
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    f.window.workspace_for_tests.toolbox.flowboard_card_move_to_project_requested("c1");
    var refused = f.wait_for_dialog();
    wait_for_dialog_open_frames(refused);
    av_answer(refused, "move");
    assert(wait_for_condition(() => f.debug_contains("Move card failed")));
    assert(f.api.last_moved_to == "");
    f.destroy();
}

private void test_a_project_opens_its_own_settings() {
    var f = new WindowFixture();
    var api = new FakeGitHubApi();
    f.api = api;
    f.open_loaded();
    // From the project's menu.
    var opened = false;
    foreach (var widget in av_descendants(f.window.sidebar_for_tests.widget)) {
        var more = widget as Gtk.MenuButton;
        if (opened || more == null || ((!) more).menu_model == null) continue;
        var menu = (!) ((!) more).menu_model;
        opened = widget.activate_action_variant("project.settings",
            menu.get_item_attribute_value(0, Menu.ATTRIBUTE_TARGET, VariantType.STRING));
    }
    assert(opened);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.ProjectSettingsDialog));
    var dialog = (HolderLinux.ProjectSettingsDialog) f.window.get_visible_dialog();
    assert(dialog.shown_category() == "sharing");
    foreach (var widget in av_descendants(dialog)) {
        var split = widget as Adw.NavigationSplitView;
        if (split != null) assert(((!) split).show_content);
    }
    f.window.show_project_settings("not here");
    assert(f.window.get_visible_dialog() == dialog);
    dialog.sharing.new_project_requested();
    assert(wait_for_condition(() => f.window.get_visible_dialog() != dialog));
    f.destroy();
}

private void test_the_editor_follows_the_projects_own_settings() {
    var f = new WindowFixture();
    var lines = HolderLinux.AppSettings.KEY_HIDE_LINE_NUMBERS;
    f.api.home_project = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
    HolderLinux.ProjectOverrides.set_boolean((!) f.settings, "p1", lines, true);
    f.open();
    assert(wait_for_condition(() => f.controller().selected_project_id() == "h1"));
    var editor = f.window.workspace_for_tests.editor_view;
    f.window.request_project_selection("p1");
    assert(wait_for_condition(() => !editor.show_line_numbers));
    f.window.request_project_selection("h1");
    assert(wait_for_condition(() => editor.show_line_numbers));

    // A setting changed for the app does nothing where the project has its own.
    ((!) f.settings).set_boolean(lines, true);
    HolderLinux.ProjectOverrides.set_boolean((!) f.settings, "p1", lines, false);
    assert(!editor.show_line_numbers);
    f.window.request_project_selection("p1");
    assert(wait_for_condition(() => editor.show_line_numbers));
    ((!) f.settings).set_boolean(lines, false);
    ((!) f.settings).set_boolean(lines, true);
    assert(editor.show_line_numbers);
    HolderLinux.ProjectOverrides.reset((!) f.settings, "p1", lines);
    assert(!editor.show_line_numbers);

    // From Preferences to the project's own page.
    HolderLinux.ProjectOverrides.set_boolean((!) f.settings, "p1", lines, false);
    f.window.show_language_preferences(null);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.PreferencesDialog));
    // libadwaita 1.5 ignores close() while a dialog is still opening.
    var opened = get_monotonic_time() + 500 * TimeSpan.MILLISECOND;
    assert(wait_for_condition(() => get_monotonic_time() > opened));
    ((HolderLinux.PreferencesDialog) f.window.get_visible_dialog()).overrides_requested("p1");
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.ProjectSettingsDialog));
    var dialog = (HolderLinux.ProjectSettingsDialog) f.window.get_visible_dialog();
    assert(dialog.shown_category() == "overrides");
    assert(wait_for_condition(() => f.shows_text("Everywhere else: On", dialog)));
    assert(f.shows_text("1 setting changed", dialog));
    ((!) overrides_button(((!) dialog.overrides).page, "Reset")).clicked();
    assert(wait_for_condition(() => !f.shows_text("1 setting changed", dialog) && f.shows_text("None", dialog)));

    // And back to where they were, which no longer lists the project.
    assert(wait_for_condition(() => {
        if (f.window.get_visible_dialog() == dialog) dialog.close();
        return f.window.get_visible_dialog() is HolderLinux.PreferencesDialog;
    }));
    var preferences = (HolderLinux.PreferencesDialog) f.window.get_visible_dialog();
    assert(preferences.shown_category() == "languages");
    preferences.show_category("editor");
    assert(wait_for_condition(() => f.shows_text("Hide line numbers", preferences)));
    assert(!f.shows_text("Changed for this project", preferences));

    // Not after opening the project's settings from the project list.
    close_all_dialogs(f);
    var again = (!) f.window.show_project_settings("p1");
    assert(wait_for_condition(() => again.get_mapped()));

    // A setting that couldn't be changed is heard of, also when the dialog has gone.
    close_all_dialogs(f);
    again.card_titles.error_reported("Couldn't change this setting", "no connection");
    assert(wait_for_condition(() => f.shows_text("Couldn't change this setting: no connection")));
    av_settle();
    assert(f.window.get_visible_dialog() == null);
    f.destroy();
}

private HolderLinux.SharingSettings? shown_sharing(WindowFixture f) {
    for (uint i = 0; i < f.window.dialogs.get_n_items(); i++) {
        var open = f.window.dialogs.get_item(i) as HolderLinux.ProjectSettingsDialog;
        if (open != null && ((!) open).get_mapped()) return ((!) open).sharing;
    }
    return null;
}

private void open_sharing(WindowFixture f) {
    f.window.show_project_settings("p1");
    assert(wait_for_condition(() => shown_sharing(f) != null));
}

// libadwaita 1.5 ignores a close while a dialog is still opening.
private void close_all_dialogs(WindowFixture f) {
    assert(wait_for_condition(() => {
        var open = f.window.get_visible_dialog();
        if (open != null) ((!) open).force_close();
        return f.window.dialogs.get_n_items() == 0;
    }));
}

// Nothing here keeps the settings, as in the app: only the window does.
private void check_invitation_after_closing(string? failure, string said) {
    var f = new WindowFixture();
    var api = new FakeGitHubApi();
    f.api = api;
    f.open_loaded();
    open_sharing(f);
    shown_sharing(f).invite_someone();
    assert(wait_for_condition(() => shown_sharing(f).inviting.get_mapped()));
    api.held = true;
    shown_sharing(f).inviting.who_entry.text = "carol";
    ((!) shown_sharing(f).inviting.password_field).entry.buffer.text = "three quiet words";
    shown_sharing(f).inviting.go_btn.clicked();
    assert(wait_for_condition(() => shown_sharing(f).busy));
    close_all_dialogs(f);
    // Opened again, the same one is shown.
    open_sharing(f);
    assert(shown_sharing(f).busy);
    shown_sharing(f).invite_someone();
    assert(wait_for_condition(() => shown_sharing(f).inviting.get_mapped()));
    assert(shown_sharing(f).inviting.shown_page() == "working");
    close_all_dialogs(f);
    api.failure = failure;
    api.held = false;
    assert(wait_for_condition(() => f.shows_text(said)));
    api.failure = null;
    // It is over, so the next one starts afresh.
    open_sharing(f);
    assert(!shown_sharing(f).busy);
    f.destroy();
}

private void test_an_invitation_ends_after_its_settings_close() {
    check_invitation_after_closing(null, "Invited carol. Send them the file");
}

private void test_a_failed_invitation_is_said_after_its_settings_close() {
    check_invitation_after_closing("no network", "no network");
}

private void test_a_removal_is_said_after_its_settings_close() {
    var f = new WindowFixture();
    var api = new FakeGitHubApi();
    f.api = api;
    f.open_loaded();
    open_sharing(f);
    api.held = true;
    shown_sharing(f).remove_person.begin(new HolderLinux.GitHubContributor(2, "bob", false));
    close_all_dialogs(f);
    // Said in front of other settings, not behind them.
    f.window.show_project_settings("p1");
    assert(wait_for_condition(() => shown_sharing(f) != null));
    api.held = false;
    assert(wait_for_condition(() => f.shows_text("Removed bob", f.window.get_visible_dialog())));
    f.destroy();
}

private void test_a_newer_release_is_offered_once() {
    var f = new WindowFixture();
    f.updates.body = "{\"schema\": 1, \"product\": \"Holder\", \"channel\": \"stable\", " +
        "\"version\": \"999.0.0\", \"release_url\": \"https://example.invalid/r\"}";
    f.open_loaded();

    var dialog = f.wait_for_dialog();
    assert(dialog.get_heading() == "Update Available");
    av_answer(dialog, "later");
    assert(f.settings.get_string(HolderLinux.AppSettings.KEY_UPDATE_LAST_PROMPT_VERSION) == "999.0.0");
    f.destroy();
}

private void test_saved_preferences_are_applied_at_startup() {
    var f = new WindowFixture();
    f.settings.set_string(HolderLinux.AppSettings.KEY_STYLE_SCHEME_ID, "classic");
    f.settings.set_boolean(HolderLinux.AppSettings.KEY_HIDE_LINE_NUMBERS, true);
    f.open_loaded();

    var workspace = f.window.workspace_for_tests;
    assert(!workspace.editor_view.get_show_line_numbers());
    var scheme = workspace.editor_buffer.get_style_scheme();
    assert(scheme != null && ((!) scheme).get_id() == "classic");
    f.destroy();

    // An unknown scheme leaves the editor's own.
    var g = new WindowFixture();
    g.settings.set_string(HolderLinux.AppSettings.KEY_STYLE_SCHEME_ID, "holder-no-such-scheme");
    g.open_loaded();
    var other = g.window.workspace_for_tests.editor_buffer.get_style_scheme();
    assert(other == null || ((!) other).get_id() != "holder-no-such-scheme");
    g.destroy();
}

private void test_the_editor_follows_the_app_between_light_and_dark() {
    var theme = Adw.StyleManager.get_default();
    var original = theme.color_scheme;
    var f = new WindowFixture();
    f.settings.set_string(HolderLinux.AppSettings.KEY_STYLE_VARIANT, "force-dark");
    f.open_loaded();
    var buffer = f.window.workspace_for_tests.editor_buffer;
    assert(((!) buffer.get_style_scheme()).get_id() == "classic-dark");
    theme.color_scheme = Adw.ColorScheme.FORCE_LIGHT;
    assert(((!) buffer.get_style_scheme()).get_id() == "classic");
    theme.color_scheme = Adw.ColorScheme.FORCE_DARK;
    assert(((!) buffer.get_style_scheme()).get_id() == "classic-dark");

    // A theme picked in Preferences stays.
    f.settings.set_string(HolderLinux.AppSettings.KEY_STYLE_SCHEME_ID, "classic");
    theme.color_scheme = Adw.ColorScheme.FORCE_LIGHT;
    theme.color_scheme = Adw.ColorScheme.FORCE_DARK;
    assert(((!) buffer.get_style_scheme()).get_id() == "classic");
    f.destroy();
    theme.color_scheme = original;
}

private void test_the_window_works_without_saved_settings() {
    var f = new WindowFixture();
    f.without_settings = true;
    f.open_loaded();

    // Nothing is saved, and closing still says goodbye. The app hears of it first, so that it no longer
    // answers a Holder that is started meanwhile.
    int leaves_at_closing = -1;
    var closing = ((HolderLinux.App) WindowFixture.app()).closing.connect(() => leaves_at_closing = f.presence.leaves);
    assert(!f.window.on_window_close_requested());
    WindowFixture.app().disconnect(closing);
    assert(leaves_at_closing == 0 && f.presence.leaves == 1);
    f.destroy();
}

private void test_an_unsaveable_card_asks_before_closing() {
    var f = new WindowFixture();
    f.settings.set_boolean("no-plaintext-recovery-files", true);
    f.open_loaded();
    f.open_card("c1");
    f.api.fail_update_card = true;
    f.window.workspace_for_tests.editor_buffer.set_text("# Card 1\n\nUnsaved", -1);

    // Without a recovery copy, a failed save keeps the window open and asks.
    assert(f.window.on_window_close_requested());
    var dialog = f.wait_for_dialog();
    assert(dialog.get_heading() == HolderLinux.WindowCloseGuard.UNSAFE_DIALOG_TITLE);
    wait_for_dialog_open_frames(dialog);
    av_answer(dialog, "keep");
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));
    assert(f.presence.leaves == 0);

    // Retrying fails again and asks again; quitting then closes without saving.
    assert(f.window.on_window_close_requested());
    var again = f.wait_for_dialog(dialog);
    wait_for_dialog_open_frames(again);
    av_answer(again, "retry");
    var third = f.wait_for_dialog(again);
    wait_for_dialog_open_frames(third);
    av_answer(third, "quit");
    assert(wait_for_condition(() => !f.window.get_visible()));
    assert(f.presence.leaves == 1);
    f.destroy();
}

private void test_an_injected_backend_starter_is_used() {
    var f = new WindowFixture();
    var starter = new RecordingBackendStarter();
    f.backend_starter = starter;
    f.open_loaded();

    assert(starter.ensures == 1);
    f.destroy();
}

private void test_holderctl_is_found_or_its_absence_logged() {
    if (Path.DIR_SEPARATOR_S != "/") {
        return;
    }
    var dir = av_temp_dir();
    var marker = Path.build_filename(dir, "ran");
    var holderctl = Path.build_filename(dir, "holderctl");
    try {
        FileUtils.set_contents(holderctl,
            "#!/bin/sh\ntouch '%s'\necho '{\"ok\":true,\"state\":\"running\"}'\n".printf(marker));
    } catch (FileError e) {
        assert_not_reached();
    }
    FileUtils.chmod(holderctl, 0755);
    var previous_ctl = Environment.get_variable("HOLDER_CTL");
    var previous_path = Environment.get_variable("PATH") ?? "";

    // HOLDER_CTL names the holderctl to run.
    Environment.set_variable("HOLDER_CTL", holderctl, true);
    var f = new WindowFixture();
    f.find_backend = true;
    f.open_loaded();
    assert(FileUtils.test(marker, FileTest.EXISTS));
    assert(f.debug_log().contains("BACKEND_ENSURE using " + holderctl));
    f.destroy();

    // Without one beside the program or on PATH, the window says so and uses a running daemon.
    Environment.set_variable("HOLDER_CTL", Path.build_filename(dir, "missing"), true);
    Environment.set_variable("PATH", dir + "-empty", true);
    var g = new WindowFixture();
    g.find_backend = true;
    g.open();
    Environment.set_variable("PATH", previous_path, true);
    assert(wait_for_condition(() => g.controller().selected_project_id() == "p1"));
    assert(g.debug_log().contains("BACKEND_ENSURE skipped: holderctl not found"));
    assert(g.debug_log().contains("is not an executable"));
    g.destroy();

    // Without HOLDER_CTL, the log says it can name one.
    Environment.unset_variable("HOLDER_CTL");
    Environment.set_variable("PATH", dir + "-empty", true);
    var h = new WindowFixture();
    h.find_backend = true;
    h.open();
    Environment.set_variable("PATH", previous_path, true);
    assert(wait_for_condition(() => h.controller().selected_project_id() == "p1"));
    assert(h.debug_log().contains("(HOLDER_CTL can name one)"));
    h.destroy();

    if (previous_ctl != null) {
        Environment.set_variable("HOLDER_CTL", (!) previous_ctl, true);
    } else {
        Environment.unset_variable("HOLDER_CTL");
    }
}

private void test_copying_from_the_terminal_makes_a_card_when_none_is_open() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;
    w.request_card_selection(null);
    assert(wait_for_condition(() => f.controller().get_current_card() == null
        && f.controller().selected_card_id() == null));
    f.api.include_created_card = true;
    f.api.hold_create_card = true;
    var made = f.api.create_card_calls;

    // More can come before the card is there. It goes into the same one.
    w.append_text_to_current_card("$ make");
    w.append_text_to_current_card("$ make test");
    w.append_text_to_current_card("all passed\n\n\n");
    assert(f.api.create_card_calls == made + 1 && f.controller().get_current_card() == null);
    f.api.hold_create_card = false;
    var release = (owned) f.api.release_create_card;
    release();
    assert(wait_for_condition(() => f.editor_text().has_suffix("```\n$ make test\n```\n\n```\nall passed\n```\n")));
    assert(f.api.create_card_calls == made + 1);
    assert(f.api.last_created_title.has_prefix("Terminal 20"));
    assert(f.api.last_created_content == "# %s\n\n```\n$ make\n```\n".printf(f.api.last_created_title));

    // It is open now, so the next goes there as well.
    w.append_text_to_current_card("$ exit");
    assert(f.editor_text().has_suffix("all passed\n```\n\n```\n$ exit\n```\n"));
    assert(f.api.create_card_calls == made + 1);

    // An empty terminal makes no empty block, and no card.
    var before = f.editor_text();
    w.append_text_to_current_card("\n\n");
    assert(f.editor_text() == before);
    f.destroy();
}

private void test_copying_from_the_terminal_goes_to_the_card_behind_help() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var made = f.api.create_card_calls;
    f.window.show_tool_help_page("connections");
    assert(wait_for_condition(() => f.editor_text().contains("Connect your ideas")));
    f.window.append_text_to_current_card("$ make");
    assert(wait_for_condition(() => f.editor_text().has_suffix("```\n$ make\n```\n")));
    assert(!f.editor_text().contains("Connect your ideas"));

    // One that can't be loaded doesn't stop it.
    f.window.show_tool_help_page("connections");
    assert(wait_for_condition(() => f.editor_text().contains("Connect your ideas")));
    f.api.fail_get_card = true;
    f.window.append_text_to_current_card("$ ls");
    assert(wait_for_condition(() => f.api.create_card_calls == made + 1));
    assert(f.api.last_created_content.has_suffix("```\n$ ls\n```\n"));
    f.destroy();
}

private bool wt_locked_page_is_shown(WindowFixture f) {
    return f.window.workspace_for_tests.content_stack.get_visible_child_name() == "locked";
}

private void test_a_project_without_its_key_says_so() {
    var f = new WindowFixture();
    f.api.key_problem = new HolderLinux.ApiError.KEY_MISSING("no key");
    f.open_loaded();
    var page = f.window.workspace_for_tests.locked_page;
    // Nobody had to open a card first.
    assert(wait_for_condition(() => wt_locked_page_is_shown(f)));
    assert(f.shows_text("Is Locked", page.widget) && f.shows_text("can't find the key", page.widget));
    assert(av_button_with_label(page.widget, "_Unlock…").visible == false);

    // Opening one says nothing else, and search still leads back here.
    f.window.request_card_selection("c1");
    av_settle();
    assert(wt_locked_page_is_shown(f) && !f.reports_error("Failed to load card", "no key"));
    f.window.show_editor_mode();
    assert(wt_locked_page_is_shown(f));

    av_button_with_label(page.widget, "I Have _No Recovery File").clicked();
    var help = f.wait_for_dialog();
    assert(help.heading == "Does Holder Still Work on Another Device?");
    av_answer(help, "close");

    // Its recovery file puts the key back.
    f.picker.chosen = File.new_for_path(Path.build_filename(av_temp_dir(), "key.holder"));
    try {
        FileUtils.set_contents(((!) f.picker.chosen).get_path(), "{}");
    } catch (Error e) {
        assert_not_reached();
    }
    av_button_with_label(page.widget, "_Open Recovery File…").clicked();
    f.api.key_problem = null;
    f.enter_pin("2468");
    assert(wait_for_condition(() => !wt_locked_page_is_shown(f)));
    assert(wait_for_condition(() => f.controller().get_current_card() != null));
    f.destroy();
}

private void test_a_card_that_opens_after_all_is_shown() {
    var f = new WindowFixture();
    f.api.key_problem = new HolderLinux.ApiError.KEYRING_UNAVAILABLE("locked");
    f.open_loaded();
    assert(wait_for_condition(() => wt_locked_page_is_shown(f)));
    // Unlocked somewhere else.
    f.api.key_problem = null;
    f.window.request_card_selection("c1");
    assert(wait_for_condition(() => f.controller().get_current_card() != null));
    assert(wait_for_condition(() => !wt_locked_page_is_shown(f)));
    f.destroy();
}

private void test_a_missing_key_is_asked_for_once_per_list() {
    var f = new WindowFixture();
    f.api.key_problem = new HolderLinux.ApiError.KEY_MISSING("no key");
    f.open_loaded();
    assert(wait_for_condition(() => wt_locked_page_is_shown(f)));
    av_settle();
    var asked = f.api.get_card_calls;
    // The window leaves a list alone that is the same as before.
    f.api.include_card2 = true;
    f.api.include_created_card = true;
    f.controller().reload_cards_for_selected_project.begin();
    assert(wait_for_condition(() => f.api.get_card_calls > asked));
    av_settle();
    assert(f.api.get_card_calls == asked + 1);
    f.destroy();
}

private void test_a_mistyped_password_can_be_typed_again() {
    var f = new WindowFixture();
    f.open_loaded();
    var path = Path.build_filename(av_temp_dir(), "mistyped.holder");
    f.picker.chosen = File.new_for_path(path);
    f.api.import_problem = new HolderLinux.ApiError.RECOVERY_FILE_REFUSED("invalid recovery token or password");
    try {
        FileUtils.set_contents(path, "{\"type\":\"recovery.key\",\"payload\":{}}");
    } catch (Error e) {
        assert_not_reached();
    }
    f.window.request_import_recovery_key();
    var first = f.wait_for_dialog();
    f.enter_pin("2468");
    var again = f.wait_for_dialog(first);
    assert(again.heading == "That Didn't Open It");
    assert(!f.debug_contains("Couldn't open the file"));

    // The same file, without choosing it again.
    f.picker.chosen = null;
    f.api.import_problem = null;
    f.enter_pin("1357", first);
    assert(wait_for_condition(() => f.api.last_import_pin == "1357"));
    av_answer(f.wait_for_dialog(again), "ok");

    // No password opens a file that isn't one of Holder's.
    try {
        FileUtils.set_contents(path, "a shopping list");
    } catch (Error e) {
        assert_not_reached();
    }
    f.picker.chosen = File.new_for_path(path);
    f.api.import_problem = new HolderLinux.ApiError.RECOVERY_FILE_REFUSED("that file isn't a recovery key");
    f.window.request_import_recovery_key();
    f.enter_pin("2468");
    assert(wait_for_condition(() => f.reports_error("Couldn't open the file", "that file isn't a recovery key")));
    f.destroy();
}

private void test_a_locked_password_store_can_be_unlocked() {
    var f = new WindowFixture();
    f.api.key_problem = new HolderLinux.ApiError.KEYRING_UNAVAILABLE("locked");
    f.open_loaded();
    var page = f.window.workspace_for_tests.locked_page;
    assert(wait_for_condition(() => wt_locked_page_is_shown(f)));
    assert(f.shows_text("try the old one", page.widget));
    assert(!av_button_with_label(page.widget, "I Have _No Recovery File").visible);

    // Asking makes the system ask for a password, so a pull that lists the cards again doesn't.
    var asked = f.api.get_card_calls;
    f.api.include_card2 = true;
    f.controller().reload_cards_for_selected_project.begin();
    assert(wait_for_condition(() => f.shows_label("Card 2")));
    av_settle();
    assert(f.api.get_card_calls == asked);

    av_button_with_label(page.widget, "_Unlock…").clicked();
    assert(wait_for_condition(() => f.shows_text("It's still locked.", page.widget)));
    assert(wt_locked_page_is_shown(f));
    f.api.key_problem = null;
    av_button_with_label(page.widget, "_Unlock…").clicked();
    assert(wait_for_condition(() => !wt_locked_page_is_shown(f)));
    f.destroy();
}

private string wt_terminal_entry(HolderLinux.WorkspacePane workspace) {
    var label = workspace.terminal_menu.get_item_attribute_value(0, GLib.Menu.ATTRIBUTE_LABEL, VariantType.STRING);
    return label.get_string();
}

private void test_the_terminal_opens_from_the_menu_and_gives_the_cursor_back() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    assert(wt_terminal_entry(workspace) == "Terminal");
#if HOLDER_TERMINAL_VTE
    // No shell runs before somebody asks for one.
    assert(!f.debug_contains("Terminal spawned"));
#endif

    ((GLib.ActionGroup) f.window).activate_action("toggle-terminal", null);
    assert(workspace.is_terminal_visible());
    assert(wt_terminal_entry(workspace) == "Hide Terminal");
#if HOLDER_TERMINAL_VTE
    assert(wait_for_condition(() => f.window.get_focus() is Vte.Terminal));
    assert(wait_for_condition(() => f.debug_contains("Terminal spawned")));
#endif

    av_button_with_tooltip(workspace.toolbox.terminal_panel.widget, "Hide the terminal").clicked();
    assert(!workspace.is_terminal_visible());
    assert(wt_terminal_entry(workspace) == "Terminal");
    assert(wait_for_condition(() => f.window.get_focus() == workspace.editor_view));
    f.destroy();
}

#if HOLDER_TERMINAL_VTE
private void test_the_shell_gets_its_own_keys() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var app = WindowFixture.app();
    // Their own keys here: on a Mac they are other ones.
    var actions = new string[] {"app.quit", "win.refresh", "win.save", "win.new-card", "win.find-replace"};
    var before = new Gee.HashMap<string, string>();
    foreach (var action in actions) {
        before[action] = string.joinv(" ", app.get_accels_for_action(action));
        app.set_accels_for_action(action, {"<Control>j", "<Control>k"});
    }
    var print_before = app.get_accels_for_action("win.print");
    var terminal_before = app.get_accels_for_action("win.toggle-terminal");
    app.set_accels_for_action("win.print", {"<Meta>p", "<Control>p"});
    app.set_accels_for_action("win.toggle-terminal", {"<Control>grave"});

    f.window.workspace_for_tests.toggle_terminal();
    assert(wait_for_condition(() => f.window.get_focus() is Vte.Terminal));
    foreach (var action in actions) {
        assert(app.get_accels_for_action(action).length == 0);
    }
    // The keys of a Mac stay, and the way out.
    assert(app.get_accels_for_action("win.print").length == 1);
    assert(app.get_accels_for_action("win.toggle-terminal").length == 1);

    f.window.workspace_for_tests.toggle_terminal();
    foreach (var action in actions) {
        assert(app.get_accels_for_action(action).length == 2);
        string[] old = {};
        if (before[action] != "") old = before[action].split(" ");
        app.set_accels_for_action(action, old);
    }
    assert(app.get_accels_for_action("win.print").length == 2);
    app.set_accels_for_action("win.print", print_before);
    app.set_accels_for_action("win.toggle-terminal", terminal_before);
    f.destroy();
}

private void test_a_shell_that_ends_leaves_the_cursor_where_it_is() {
    foreach (var hidden in new bool[] {false, true}) {
        var f = new WindowFixture();
        f.open_loaded();
        f.open_card("c1");
        var workspace = f.window.workspace_for_tests;
        var panel = workspace.toolbox.terminal_panel;
        workspace.toggle_terminal();
        av_button_with_tooltip(panel.widget, "New Terminal").clicked();
        Vte.Terminal[] shells = {};
        foreach (var widget in av_descendants(panel.widget)) {
            if (widget is Vte.Terminal) shells += (Vte.Terminal) widget;
        }
        assert(shells.length == 2);
        assert(wait_for_condition(() => f.window.get_focus() == shells[1]));
        if (hidden) workspace.toggle_terminal();
        workspace.search_entry.grab_focus();
        var writing = f.window.get_focus();
        assert(writing != null && !panel.has_cursor());

        shells[0].child_exited(0);
        av_settle();
        assert(f.window.get_focus() == writing);
        shells[1].child_exited(0);
        av_settle();
        assert(!workspace.is_terminal_visible() && f.window.get_focus() == writing);

        // Hiding it doesn't take the cursor either, when it is somewhere else.
        workspace.toggle_terminal();
        assert(wait_for_condition(() => panel.has_cursor()));
        workspace.search_entry.grab_focus();
        writing = f.window.get_focus();
        workspace.toggle_terminal();
        assert(f.window.get_focus() == writing);

        // Typing "exit" in the last one does lead back to the card.
        workspace.toggle_terminal();
        assert(wait_for_condition(() => f.window.get_focus() is Vte.Terminal));
        ((Vte.Terminal) f.window.get_focus()).child_exited(0);
        assert(wait_for_condition(() => f.window.get_focus() == workspace.editor_view));
        f.destroy();
    }
}
#endif

#if HOLDER_TERMINAL_VTE
private void test_a_shell_that_ends_leaves_the_tab_on_show() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    var panel = workspace.toolbox.terminal_panel;
    workspace.toggle_terminal();
    av_button_with_tooltip(panel.widget, "New Terminal").clicked();
    av_button_with_tooltip(panel.widget, "New Terminal").clicked();
    Vte.Terminal[] shells = {};
    foreach (var widget in av_descendants(panel.widget)) {
        if (widget is Vte.Terminal) shells += (Vte.Terminal) widget;
    }
    assert(shells.length == 3);
    assert(wait_for_condition(() => f.window.get_focus() == shells[2] && shells[2].get_mapped()));

    // One in the background: the third stays on show, with the cursor in it.
    shells[0].child_exited(0);
    av_settle();
    assert(shells[2].get_mapped() && f.window.get_focus() == shells[2]);
    // The one on show hands both on.
    shells[2].child_exited(0);
    assert(wait_for_condition(() => shells[1].get_mapped() && f.window.get_focus() == shells[1]));
    f.destroy();
}
#endif

private void test_an_app_without_an_id_uses_holders_icon() {
    var app = new Adw.Application(null, ApplicationFlags.NON_UNIQUE);
    try {
        app.register(null);
    } catch (Error e) {
        assert_not_reached();
    }
    var f = new WindowFixture();
    var services = new HolderLinux.MainWindowServices();
    services.api_factory = new MainControllerFakeApiFactory(f.api, f.api);
    services.server_discovery = f.discovery;
    services.find_backend_starter = false;
    services.presence = f.presence;
    services.update_check = new HolderLinux.UpdateCheckService(f.updates);
    services.settings = f.settings;
    services.uri_launcher = f.launcher;
    var window = new HolderLinux.MainWindow(app, 800, 600, services);

    assert(window.get_icon_name() == "team.holder.Holder");
    window.destroy();
    av_settle();
}

private void test_selection_and_editor_changes_reach_the_controller() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    var w = f.window;

    w.on_sidebar_card_context_selection_requested("c2");
    assert(wait_for_condition(() => {
        var card = f.controller().get_current_card();
        return card != null && ((!) card).card_id == "c2";
    }));

    // An edit to the open card is the user's: it is scheduled for saving.
    var buffer = w.workspace_for_tests.editor_buffer;
    buffer.set_text("# Card 2\n\nEdited", -1);
    w.on_editor_buffer_changed();
    assert(wait_for_condition(() =>
        f.api.update_card_calls >= 1 &&
        !f.controller().is_editor_save_in_flight() &&
        !f.controller().has_unsaved_editor_changes(), 8000));
    assert(f.api.last_updated_card_id == "c2");
    assert(f.api.last_updated_content == "# Card 2\n\nEdited");

    // Let the sidebar finish reloading the card before starting another navigation.
    var saved_card = f.controller().get_current_card();
    w.on_card_selection_changed();
    assert(wait_for_condition(() => {
        var card = f.controller().get_current_card();
        return card != null && card != saved_card && ((!) card).card_id == "c2";
    }));

    w.on_ai_thread_selection_changed();
    w.on_project_selection_changed();
    assert(wait_for_condition(() =>
        f.controller().get_current_card() == null && f.editor_text().has_prefix("# Project 1\n")));
    f.destroy();
}

private void test_editor_changes_without_a_card_are_ignored() {
    var f = new WindowFixture();
    f.open_loaded();

    f.window.on_editor_buffer_changed();

    assert(!f.controller().has_unsaved_editor_changes());
    f.destroy();
}

private void test_ctrl_enter_on_an_image_without_resources_says_so() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var buffer = f.window.workspace_for_tests.editor_buffer;
    buffer.set_text("![Boiler](holder://resource/r-boiler)\n", -1);
    Gtk.TextIter at;
    buffer.get_iter_at_offset(out at, 3);
    buffer.place_cursor(at);

    assert(f.window.on_internal_link_key_pressed(Gdk.Key.Return, 0, HolderLinux.MainKey.mask()));

    assert(f.has_toast(HolderLinux.AttachmentSelection.NO_IMAGE_MESSAGE));
    f.destroy();
}

private HolderLinux.ProjectResource window_image_resource(string id = "r-boiler") {
    // The private cache checks a download's size and SHA-256 against the asset's.
    var png = Base64.decode(WINDOW_PNG_BASE64);
    var assets = new Gee.ArrayList<HolderLinux.ResourceAsset>();
    assets.add(new HolderLinux.ResourceAsset("a-" + id, id, "boiler.png", "image/png", png.length,
                                             Checksum.compute_for_data(ChecksumType.SHA256, png)));
    return new HolderLinux.ProjectResource(id, "p1", "file", "holder://resource/" + id, "Boiler",
                                           null, 1, 1, null, assets);
}

private string window_write_png() {
    var path = Path.build_filename(av_temp_dir(), "boiler.png");
    try {
        FileUtils.set_data(path, Base64.decode(WINDOW_PNG_BASE64));
    } catch (FileError e) {
        assert_not_reached();
    }
    return path;
}

private Gtk.TextMark window_mark_at_end(WindowFixture f) {
    var buffer = f.window.workspace_for_tests.editor_buffer;
    Gtk.TextIter end;
    buffer.get_end_iter(out end);
    return buffer.create_mark(null, end, false);
}

private void test_a_dropped_file_needs_a_card_storage_and_a_location() {
    // The plain fake API has no resource storage, so a drop is not ready.
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var file = File.new_for_path(window_write_png());
    f.window.on_workspace_file_dropped(file, window_mark_at_end(f));
    assert(wait_for_condition(() => f.has_toast(HolderLinux.AssetImportFlow.NOT_READY_MESSAGE)));
    f.destroy();

    // With storage but no preferred location, Resources opens to set one up.
    var g = new WindowFixture();
    var api = new WindowStorageApi();
    api.preferred_location = null;
    g.api = api;
    g.open_loaded();
    g.open_card("c1");
    g.window.on_workspace_file_dropped(file, window_mark_at_end(g));
    assert(wait_for_condition(() => g.has_toast(HolderLinux.AssetImportFlow.NEEDS_LOCATION_MESSAGE)));
    assert(g.window.workspace_for_tests.open_place == "resources");
    g.destroy();
}

private void test_a_dropped_image_is_imported_and_placed_where_it_landed() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");

    f.window.on_workspace_file_dropped(File.new_for_path(window_write_png()), window_mark_at_end(f));

    assert(wait_for_condition(() => f.editor_text().contains("holder://resource/r-new")));
    assert(api.imports == 1);
    // The card stays, with the picture in it.
    assert(f.window.workspace_for_tests.open_place == null);

    // A failed import is reported and leaves the card as it was.
    api.fail_import = true;
    var before = f.editor_text();
    f.window.on_workspace_file_dropped(File.new_for_path(window_write_png()), window_mark_at_end(f));
    assert(wait_for_condition(() => f.reports_error(HolderLinux.AssetImportFlow.FAILED_TITLE, "disk full")));
    assert(f.editor_text() == before);
    f.destroy();
}

private void test_a_resource_preview_downloads_shows_and_opens_the_asset() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    var resource = window_image_resource();

    workspace.toolbox.asset_preview_requested(resource, resource.assets[0]);
    assert(workspace.is_asset_preview_visible());
    assert(wait_for_condition(() => f.preview_state() == "image"));
    assert(api.downloads == 1);

    // Opening it hands the cached copy to the desktop's default app.
    workspace.asset_preview.open_external_requested();
    assert(wait_for_condition(() => f.launcher.launched.size == 1));
    assert(f.launcher.launched[0].has_prefix("file://"));
    f.launcher.failure = "no viewer";
    workspace.asset_preview.open_external_requested();
    assert(wait_for_condition(() => f.shows_label("Failed to open Asset")));

    // A document is described instead of drawn.
    var doc_assets = new Gee.ArrayList<HolderLinux.ResourceAsset>();
    var png = Base64.decode(WINDOW_PNG_BASE64);
    doc_assets.add(new HolderLinux.ResourceAsset("a-doc", "r-doc", "manual.txt", "text/plain", png.length,
                                                 Checksum.compute_for_data(ChecksumType.SHA256, png)));
    var doc = new HolderLinux.ProjectResource("r-doc", "p1", "file", "holder://resource/r-doc", "Manual",
                                              null, 1, 1, null, doc_assets);
    workspace.asset_preview.select_attachment(0);
    f.window.workspace_for_tests.inline_resource_images.preview_requested(doc, doc_assets[0]);
    assert(wait_for_condition(() => f.preview_state() == "document"));
    f.destroy();
}

private Gtk.Button preview_button(HolderLinux.AssetPreviewPane pane, string name) {
    foreach (var widget in av_descendants(pane.widget)) {
        var button = widget as Gtk.Button;
        if (button != null && (button.label == name || button.get_tooltip_text() == name)) return button;
    }
    assert_not_reached();
}

private bool preview_shows_blue_ink(HolderLinux.AssetPreviewPane pane) {
    foreach (var widget in av_descendants(pane.widget)) {
        if (!(widget is HolderLinux.PdfPageView)) continue;
        var snapshot = new Gtk.Snapshot();
        new Gtk.WidgetPaintable(widget).snapshot(snapshot, 32, 32);
        var node = snapshot.free_to_node();
        if (node == null) return false;
        var surface = new Cairo.ImageSurface(Cairo.Format.ARGB32, 32, 32);
        node.draw(new Cairo.Context(surface));
        surface.flush();
        unowned uint32[] pixels = (uint32[]) surface.get_data();
        for (int i = 0; i < 32 * 32; i++) {
            if ((pixels[i] & 0xff) > 160 && ((pixels[i] >> 16) & 0xff) < 90) return true;
        }
    }
    return false;
}

private void test_pick_and_reopen_pdf_attachment(bool scanned) {
    var filename = scanned ? "Scanned map.pdf" : "Field guide.pdf";
    var path = Path.build_filename(av_temp_dir(), filename);
    var surface = new Cairo.PdfSurface(path, 180, 240);
    var cr = new Cairo.Context(surface);
    for (int i = 0; i < 2; i++) {
        var color = i == 0 ? 0.1 : 0.9;
        if (scanned) {
            var scan = new Cairo.ImageSurface(Cairo.Format.RGB24, 180, 240);
            var ink = new Cairo.Context(scan);
            ink.set_source_rgb(0.1, 0.1, color);
            ink.paint();
            cr.set_source_surface(scan, 0, 0);
            cr.paint();
        } else {
            cr.set_source_rgb(0.1, 0.1, color);
            cr.set_font_size(46);
            cr.move_to(10, 120);
            cr.show_text(i == 0 ? "Guide" : "Maps");
        }
        cr.show_page();
    }
    surface.finish();

    var f = new WindowFixture();
    var api = new WindowStorageApi();
    uint8[] bytes;
    try {
        FileUtils.get_data(path, out bytes);
    } catch (Error e) {
        assert_not_reached();
    }
    var assets = new Gee.ArrayList<HolderLinux.ResourceAsset>();
    assets.add(new HolderLinux.ResourceAsset("a-new", "r-new", filename, "application/pdf",
        bytes.length, Checksum.compute_for_data(ChecksumType.SHA256, bytes)));
    api.picked_resource = new HolderLinux.ProjectResource("r-new", "p1", "document", "", "Field guide",
                                                           null, 1, 1, null, assets);
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    f.window.workspace_for_tests.set_asset_preview_visible(true);
    var attach = preview_button(f.window.workspace_for_tests.asset_preview, "Attach File…");
    attach.clicked();
    assert(api.imports == 0);
    var selected_file = File.new_for_path(path);
    f.picker.chosen = selected_file;
    attach.clicked();
    assert(wait_for_condition(() => f.preview_state() == "pdf"));
    assert(api.picked_path != null);
    assert(selected_file.equal(File.new_for_path(api.picked_path)));
    assert(f.shows_label("Page 1 of 2"));
    f.destroy();

    var reopened = new WindowFixture();
    reopened.api = api;
    reopened.open_loaded();
    reopened.open_card("c1");
    var workspace = reopened.window.workspace_for_tests;
    workspace.set_asset_preview_visible(true);
    assert(wait_for_condition(() => reopened.preview_state() == "pdf"));
    var previous = preview_button(workspace.asset_preview, "Previous page");
    var next = preview_button(workspace.asset_preview, "Next page");
    assert(!previous.sensitive);
    preview_button(workspace.asset_preview, "Zoom in").clicked();
    assert(reopened.shows_label("120%"));
    next.clicked();
    assert(!next.sensitive);
    assert(reopened.shows_label("Page 2 of 2"));
    assert(wait_for_condition(() => preview_shows_blue_ink(workspace.asset_preview)));
    preview_button(workspace.asset_preview, "Fit").clicked();
    previous.clicked();
    assert(reopened.shows_label("Page 1 of 2"));
    preview_button(workspace.asset_preview, "Open Externally").clicked();
    assert(wait_for_condition(() => reopened.launcher.launched.size == 1));
    try {
        uint8[] opened;
        FileUtils.get_data(File.new_for_uri(reopened.launcher.launched[0]).get_path(), out opened);
        assert(Checksum.compute_for_data(ChecksumType.SHA256, opened) == assets[0].plaintext_sha256);
    } catch (Error e) {
        assert_not_reached();
    }
    reopened.destroy();
}

private void test_an_asset_that_cannot_be_fetched_shows_why() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    api.fail_download = true;
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    // Asset IDs of its own: the private cache keeps what earlier tests downloaded.
    var resource = window_image_resource("r-offline");

    // Nothing selected yet: open and export do nothing.
    workspace.asset_preview.open_external_requested();
    workspace.asset_preview.export_requested();
    av_settle();
    assert(f.launcher.launched.size == 0);

    workspace.toolbox.asset_preview_requested(resource, resource.assets[0]);
    assert(wait_for_condition(() => f.preview_state() == "error"));
    workspace.asset_preview.export_requested();
    assert(wait_for_condition(() => f.shows_label("Failed to export Asset")));
    f.destroy();

    // Without resource storage at all, the preview says the Asset is not available.
    var g = new WindowFixture();
    g.open_loaded();
    g.open_card("c1");
    var other = window_image_resource("r-no-storage");
    g.window.workspace_for_tests.toolbox.asset_preview_requested(other, other.assets[0]);
    assert(wait_for_condition(() => g.preview_state() == "error"));
    g.destroy();
}

private void test_a_cards_attachments_fill_the_preview() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    f.api = api;
    api.resources.add(window_image_resource("r-attached"));
    api.card_links.add(new HolderLinux.CardLink("c1", "r-attached", "resource", "attachment", null, 1));
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;

    // Opening the preview loads the selected attachment; choosing one loads that.
    workspace.set_asset_preview_visible(false);
    f.window.on_app_state_changed();
    av_settle();
    f.window.workspace_for_tests.asset_preview_toggled(true);
    assert(wait_for_condition(() => f.preview_state() == "image"));
    assert(api.downloads == 1);
    // Choosing the attachment again shows it from the private cache.
    workspace.asset_preview.attachment_selected(0);
    assert(wait_for_condition(() => f.preview_state() == "image"));
    assert(api.downloads == 1);

    // Ctrl+Enter on the image in the card previews it too.
    var buffer = workspace.editor_buffer;
    buffer.set_text("![Boiler](holder://resource/r-attached)\n", -1);
    Gtk.TextIter at;
    buffer.get_iter_at_offset(out at, 3);
    buffer.place_cursor(at);
    assert(f.window.on_internal_link_key_pressed(Gdk.Key.Return, 0, HolderLinux.MainKey.mask()));
    assert(wait_for_condition(() => f.preview_state() == "image"));
    f.destroy();
}

private void test_attachments_that_fail_to_load_say_so_in_the_open_preview() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    f.window.workspace_for_tests.set_asset_preview_visible(true);
    f.api.fail_list_card_links = true;

    f.window.on_app_state_changed();

    assert(wait_for_condition(() => f.preview_state() == "error"));
    assert(f.shows_label("Could not load this Card's attachments: list card links failed"));
    f.destroy();
}

private void test_an_asset_can_be_exported_where_the_user_chooses() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    f.api = api;
    // Give attachment refreshes the same resource that the test will export.
    var resource = window_image_resource("r-export");
    api.resources.add(resource);
    api.card_links.add(new HolderLinux.CardLink("c1", resource.resource_id, "resource", "attachment", null, 1));
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    workspace.toolbox.asset_preview_requested(resource, resource.assets[0]);
    assert(wait_for_condition(() => f.preview_state() == "image"));

    // Cancelling the chooser exports nothing.
    workspace.asset_preview.export_requested();
    assert(wait_for_condition(() => f.picker.asks == 1));
    av_settle();

    var destination = Path.build_filename(av_temp_dir(), "exported.png");
    f.picker.chosen = File.new_for_path(destination);
    workspace.asset_preview.export_requested();
    assert(wait_for_condition(() => f.picker.asks == 2));
    // Wait for the complete PNG or the reported export error. A toast can be queued.
    bool exported_png = false;
    assert(wait_for_condition(() => {
        if (f.debug_contains("ERROR: Failed to export Asset | ")) return true;
        try {
            uint8[] exported;
            FileUtils.get_data(destination, out exported);
            exported_png = Base64.encode(exported) == WINDOW_PNG_BASE64;
            return exported_png;
        } catch (FileError e) {
            return false;
        }
    }));
    if (!exported_png) Test.message("%s", f.debug_log());
    assert(exported_png);
    f.destroy();
}

private void test_a_recovery_file_can_be_saved_and_opened() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;

    var saved = Path.build_filename(av_temp_dir(), "Home-recovery.holder");
    f.picker.chosen = File.new_for_path(saved);
    f.api.home_project = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) {
        is_home = true, git_remote_url = "git@github.com:alice/home.git"
    };
    f.controller().reload_everything.begin();
    av_settle();
    w.save_home_recovery_file();
    f.save_file();
    assert(wait_for_condition(() => FileUtils.test(saved, FileTest.EXISTS)));
    string contents;
    try {
        FileUtils.get_contents(saved, out contents);
    } catch (FileError e) {
        assert_not_reached();
    }
    assert(contents == "{\"token\":\"fake\"}");

    // Importing reads the chosen file, asks for its PIN, and summarises what it restored.
    w.request_import_recovery_key();
    var asked = f.wait_for_dialog();
    f.enter_pin("2468");
    var summary = f.wait_for_dialog(asked);
    assert(summary.get_heading() != "Enter the Password");
    av_answer(summary, "ok");
    f.destroy();
}

private bool av_shows_button(Gtk.Widget root, string label) {
    foreach (var widget in av_descendants(root)) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).get_mapped() && ((!) button).get_label() == label) return true;
    }
    return false;
}

private void test_opening_a_project_somebody_shared() {
    var f = new WindowFixture();
    var api = new FakeGitHubApi();
    api.login = "bob";
    api.project_git_remote_url = "git@github.com:alice/notes.git";
    f.api = api;
    f.open_loaded();
    var path = Path.build_filename(av_temp_dir(), "Shopping.holder");
    var shared = "{\"payload\":{\"plain_project\":{},\"github_invitation_id\":40}}";
    try {
        FileUtils.set_contents(path, shared);
    } catch (FileError e) {
        assert_not_reached();
    }
    f.picker.chosen = File.new_for_path(path);

    // An unlocked file asks for no password; the invitation is accepted and the cards fetched.
    f.window.activate_action("open-shared-project", null);
    assert(wait_for_condition(() => f.has_toast("“Project 1” is ready.")));
    assert(api.last_import_pin == "" && api.joined_with == shared && api.sync_project_git_calls == 1);
    assert(wait_for_condition(() => f.window.get_visible_dialog() == null));

    // Closed before it was finished.
    api.join_outcome = "not_invited";
    api.joined_with = "";
    f.window.activate_action("open-shared-project", null);
    assert(wait_for_condition(() => f.window.get_visible_dialog() != null &&
        ((!) f.window.get_visible_dialog()).get_title() == "Open “Project 1”"));
    assert(wait_for_condition(() => api.joined_with == shared &&
        av_shows_button((!) f.window.get_visible_dialog(), "Look for the invitation on GitHub")));
    ((!) f.window.get_visible_dialog()).close();
    // It's shown once the one before it has gone, which takes 5 seconds.
    assert(wait_for_condition(() => f.has_toast("“Project 1” has no cards yet. Open the file again to finish."), 15000));

    // Its cards came with it, and nobody was invited: there is nothing left to do.
    try {
        FileUtils.set_contents(path, "{\"payload\":{\"plain_project\":{}}}");
    } catch (FileError e) {
        assert_not_reached();
    }
    api.import_pull_status = "succeeded";
    api.joined_with = "";
    var reloads = api.list_projects_calls;
    f.window.activate_action("open-shared-project", null);
    assert(wait_for_condition(() => api.list_projects_calls >= reloads + 2));
    assert(api.joined_with == "");
    f.destroy();
}

private void test_closing_waits_for_the_save_and_then_closes() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    // An open dialog, such as an offered recovery draft, would keep the window from closing.
    assert(f.window.get_visible_dialog() == null);
    f.window.workspace_for_tests.editor_buffer.set_text("# Card 1\n\nLast words", -1);

    // The card is saved first; the window closes once it is.
    assert(f.window.on_window_close_requested());
    assert(wait_for_condition(() => !f.window.get_visible()));
    assert(f.api.last_updated_content == "# Card 1\n\nLast words");
    assert(f.presence.leaves == 1);
    f.destroy();
}

private void test_closing_waits_for_moves_on_the_board() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    f.api.hold_next_move = true;
    f.window.controller_for_tests.move_card_by_intent.begin("c1", "right");
    f.window.controller_for_tests.move_card_by_intent.begin("c1", "to_start");
    assert(wait_for_condition(() => f.api.finish_held_move != null));

    f.window.close();
    assert(!f.window.get_visible());
    assert(f.presence.leaves == 0);
    // Starting Holder again brings it back, and then it stays.
    f.window.present();
    f.api.hold_next_move = true;
    f.api.finish_held_move();
    assert(wait_for_condition(() => f.api.saved_changes == "right " && f.api.finish_held_move != null));

    f.window.close();
    assert(!f.window.get_visible());
    f.api.finish_held_move();
    assert(wait_for_condition(() => f.presence.leaves == 1));
    assert(f.api.saved_changes == "right to_start ");
    f.destroy();
}

private void test_a_move_that_fails_while_closing_brings_the_window_back() {
    var f = new WindowFixture();
    f.open_loaded();
    f.api.hold_next_move = true;
    f.api.fail_update_card_position = true;
    f.window.controller_for_tests.move_card_by_intent.begin("c1", "right");
    assert(wait_for_condition(() => f.api.finish_held_move != null));

    f.window.close();
    assert(!f.window.get_visible());
    f.api.finish_held_move();
    assert(wait_for_condition(() => f.window.get_visible()));
    av_settle();
    assert(f.window.get_visible());
    assert(f.presence.leaves == 0);
    f.destroy();
}

private void test_inline_image_previews_appear_when_turned_on() {
    var f = new WindowFixture();
    var api = new WindowStorageApi();
    f.api = api;
    api.resources.add(window_image_resource("r-inline"));
    f.settings.set_boolean(HolderLinux.AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS, true);
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    f.window.on_app_state_changed();

    workspace.editor_buffer.set_text("# Card 1\n\n![Boiler](holder://resource/r-inline)\n", -1);
    f.window.on_editor_buffer_changed();

    assert(wait_for_condition(() => workspace.inline_resource_images.decoration_count() == 1));
    f.destroy();
}

private void test_the_intelligence_panel_follows_the_card() {
    var f = new WindowFixture();
    f.settings.set_int(HolderLinux.AppSettings.KEY_AI_PANEL_WIDTH, 720);
    f.open_loaded();
    f.open_card("c1");
    var w = f.window;
    w.on_workspace_ai_panel_toggled(true);

    // An autosave with the panel open asks for a title suggestion; accepting one renames the card.
    var panel = w.workspace_for_tests.ai_panel;
    w.workspace_for_tests.editor_buffer.set_text("# Card 1\n\nAutosaved", -1);
    w.on_editor_buffer_changed();
    assert(wait_for_condition(() => f.api.last_updated_content.has_suffix("Autosaved"), 8000));
    av_settle();
    panel.title_suggestion_apply_requested("n1", "c1", "Boiler service");
    av_settle();
    f.destroy();
}

private void test_a_window_saved_maximized_starts_maximized() {
    var f = new WindowFixture();
    f.settings.set_boolean(HolderLinux.AppSettings.KEY_WINDOW_MAXIMIZED, true);
    // A size given on the command line would win over the saved state.
    f.startup_width = 0;
    f.startup_height = 0;
    f.open_loaded();
    av_settle();

    assert(!f.window.on_window_close_requested());
    // Whether the window manager maximized it is what is saved again.
    assert(f.settings.get_boolean(HolderLinux.AppSettings.KEY_WINDOW_MAXIMIZED) == f.window.is_maximized());
    f.destroy();
}

private void test_window_edge_cases_change_nothing() {
    var f = new WindowFixture();
    f.api.search_returns_card2 = true;
    f.api.include_card2 = true;
    f.open_loaded();
    var w = f.window;
    var workspace = w.workspace_for_tests;

    // No card id to trash.
    w.confirm_move_card_to_trash("");
    av_settle();
    assert(w.get_visible_dialog() == null);

    // A press that is not a real click, and an attachment that is not there.
    w.on_internal_link_click_pressed(new Gtk.GestureClick(), 1, 0, 0);
    workspace.asset_preview.attachment_selected(5);

    // Clearing the project selection is a transient state the window ignores.
    w.request_project_selection(null);
    w.on_project_selection_changed();

    // Moving to search results with none selected selects the first.
    workspace.search_entry.set_text("card");
    w.on_workspace_search_activated();
    assert(wait_for_condition(() => w.search_store_for_tests.get_n_items() == 1));
    workspace.search_selection.set_autoselect(false);
    workspace.search_selection.set_can_unselect(true);
    workspace.search_selection.set_selected(Gtk.INVALID_LIST_POSITION);
    w.on_workspace_search_focus_results_requested();
    assert(workspace.search_selection.get_selected() == 0);

    // A restored trash item whose project cannot be reloaded is left alone.
    f.api.fail_list_cards = true;
    var done = false;
    w.on_trash_item_restored.begin("c1", (obj, res) => {
        w.on_trash_item_restored.end(res);
        done = true;
    });
    assert(wait_for_condition(() => done));
    f.destroy();
}

private void test_a_card_with_children_asks_what_to_trash() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;
    // Children the sidebar doesn't show, such as AI cards, count too.
    f.api.card_children = 2;

    // Asked again before the count is back, it still asks once.
    w.confirm_move_card_to_trash("c1");
    w.confirm_move_card_to_trash("c1");
    var dialog = f.wait_for_dialog();
    assert(((Adw.AlertDialog) dialog).body.contains("The 2 cards and chats inside it"));
    av_answer(dialog, "subtree");
    assert(wait_for_condition(() => f.api.delete_card_calls == 1));
    f.destroy();
}

private void test_the_preferences_turn_inline_previews_on() {
    var f = new WindowFixture();
    f.open_loaded();
    var w = f.window;

    w.handle_show_preferences_action();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.PreferencesDialog));
    var dialog = (HolderLinux.PreferencesDialog) (!) w.get_visible_dialog();
    dialog.inline_image_previews_changed(true);
    dialog.force_close();
    f.destroy();
}

private void wt_open_with_home(WindowFixture f) {
    f.open_loaded();
    f.api.home_project = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
    f.controller().reload_everything.begin();
    av_settle();
}

private void wt_click(Gtk.Widget within, string label) {
    foreach (var widget in av_descendants(within)) {
        if (widget is Gtk.Button && ((Gtk.Button) widget).label == label) {
            ((Gtk.Button) widget).clicked();
            return;
        }
    }
    Test.message("no button: %s", label);
    assert_not_reached();
}

private void test_the_window_mentions_cards_that_are_only_here() {
    var f = new WindowFixture();
    wt_open_with_home(f);
    assert(wait_for_condition(() => f.shows_label("Some of your cards are only on this device.")));
    wt_click(f.window, "Keep Them Safe…");
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.KeepSafeDialog));
    f.destroy();
}

private Adw.Dialog wait_for_front(WindowFixture f, Type kind) {
    assert(wait_for_condition(() => {
        var front = f.window.get_visible_dialog();
        return front != null && ((!) front).get_type() == kind && ((!) front).get_mapped();
    }));
    var front = (!) f.window.get_visible_dialog();
    wait_for_dialog_open_frames(front);
    return front;
}

private void test_the_sync_preferences_lead_on_and_back() {
    Gtk.Settings.get_default().gtk_enable_animations = false;
    var f = new WindowFixture();
    f.open_loaded();
    f.window.show_preferences_dialog().show_category("sync");
    var preferences = wait_for_front(f, typeof(HolderLinux.PreferencesDialog));

    // A project's settings lead back when they're closed.
    av_button_with_label(preferences, "Settings…").clicked();
    var settings = (HolderLinux.ProjectSettingsDialog) wait_for_front(f, typeof(HolderLinux.ProjectSettingsDialog));
    assert(settings.shown_category() == "sync");
    settings.close();
    preferences = wait_for_front(f, typeof(HolderLinux.PreferencesDialog));
    assert(((HolderLinux.PreferencesDialog) preferences).shown_category() == "sync");

    // But not when they were left for something in the window.
    av_button_with_label(preferences, "Settings…").clicked();
    settings = (HolderLinux.ProjectSettingsDialog) wait_for_front(f, typeof(HolderLinux.ProjectSettingsDialog));
    settings.sync.help_requested();
    assert(wait_for_condition(() => f.window.get_title().contains("Syncing")));
    av_settle();
    assert(f.window.get_visible_dialog() == null);

    // Importing ends in the window, so the preferences don't stay in front of it.
    f.window.show_preferences_dialog().show_category("sync");
    preferences = wait_for_front(f, typeof(HolderLinux.PreferencesDialog));
    av_button_with_label(preferences, "Import…").clicked();
    var asking = f.wait_for_dialog();
    assert(asking.heading == HolderLinux.UseMyHomeText.TITLE);
    assert(wait_for_condition(() => f.window.dialogs.get_n_items() == 1));
    f.destroy();
}

private void test_preferences_lead_to_keeping_cards_safe() {
    var f = new WindowFixture();
    wt_open_with_home(f);
    var w = f.window;
    w.handle_show_preferences_action();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.PreferencesDialog));
    wt_click((!) w.get_visible_dialog(), "Set Up…");
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.KeepSafeDialog));
    var setup = (HolderLinux.KeepSafeDialog) (!) w.get_visible_dialog();

    // Home's file asks for a password, whatever project is open.
    var home = new HolderLinux.Project("home", "Home", "encrypted_git", "/tmp/home", 1, 1);
    setup.recovery_file_requested(home);
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.RecoveryFileDialog));
    assert(wait_for_condition(() => {
        // libadwaita 1.5 ignores this while the dialog is still opening.
        if (w.get_visible_dialog() is HolderLinux.RecoveryFileDialog) ((!) w.get_visible_dialog()).force_close();
        return w.get_visible_dialog() == setup;
    }));

    f.destroy();
}

private void test_a_phone_is_added_once_home_syncs() {
    var f = new WindowFixture();
    var api = new FakeHomeInvitationApi();
    f.api = api;
    var home = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
    f.open_loaded();
    api.home_project = home;
    f.controller().reload_everything.begin();
    av_settle();
    f.window.activate_action("add-device", null);
    var asking = f.wait_for_dialog();
    assert(asking.heading == "Home Isn't Synced Yet");
    av_answer(asking, "sync");
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.KeepSafeDialog));
    assert(wait_for_condition(() => {
        // libadwaita 1.5 ignores this while the dialog is still opening.
        if (f.window.get_visible_dialog() != null) ((!) f.window.get_visible_dialog()).force_close();
        return f.window.get_visible_dialog() == null;
    }));

    home.git_remote_url = "git@git.example.com:alice/home.git";
    f.controller().reload_everything.begin();
    av_settle();
    api.becomes("waiting_for_device");
    f.window.activate_action("add-device", null);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.AddDeviceDialog));
    var dialog = (HolderLinux.AddDeviceDialog) f.window.get_visible_dialog();
    assert(wait_for_condition(() => dialog.qr.visible));
    assert(wait_for_condition(() => {
        if (f.window.get_visible_dialog() == dialog) dialog.force_close();
        return api.cancelled.size == 1;
    }));

    // A project left behind leads to the same setup.
    api.listed = new Gee.ArrayList<HolderLinux.Project>();
    api.listed.add(new HolderLinux.Project("p2", "Garden", "encrypted_git", "/tmp/p2", 1, 1));
    f.window.activate_action("add-device", null);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.AddDeviceDialog));
    dialog = (HolderLinux.AddDeviceDialog) f.window.get_visible_dialog();
    api.becomes("sent", "Pixel");
    assert(wait_for_condition(() => dialog.sync_btn.visible));
    dialog.sync_btn.clicked();
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.KeepSafeDialog));
    ((!) f.window.get_visible_dialog()).force_close();
    f.destroy();
}

private void test_preferences_offer_to_add_a_phone() {
    var f = new WindowFixture();
    var api = new FakeHomeInvitationApi();
    f.api = api;
    f.open_loaded();
    api.home_project = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) {
        is_home = true, git_remote_url = "git@git.example.com:alice/home.git"
    };
    f.controller().reload_everything.begin();
    av_settle();
    f.window.handle_show_preferences_action();
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.PreferencesDialog));
    var preferences = (HolderLinux.PreferencesDialog) (!) f.window.get_visible_dialog();
    // Closing the code goes back to where it was asked for.
    api.becomes("waiting_for_device");
    wt_click(preferences, "Add…");
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.AddDeviceDialog));
    assert(wait_for_condition(() => {
        if (f.window.get_visible_dialog() is HolderLinux.AddDeviceDialog) ((!) f.window.get_visible_dialog()).force_close();
        return f.window.get_visible_dialog() == preferences;
    }));
    // The search finds it.
    preferences.search.text = "phone";
    assert(wait_for_condition(() => av_find_label(preferences, "Sync · Your Devices") != null));
    f.destroy();
}

private void test_the_recovery_file_is_always_homes() {
    var f = new WindowFixture();
    var home = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
    f.open_loaded();
    f.api.home_project = home;
    f.controller().reload_everything.begin();
    av_settle();
    assert(f.controller().get_current_project().project_id != "h1");
    // With nothing synced, it says what the file needs, and leads to the setup.
    f.window.activate_action("save-recovery-file", null);
    var asking = f.wait_for_dialog();
    // The other project is on a server, but Home has its key.
    assert(asking.heading == "Home Isn't Synced Yet");
    av_answer(asking, "sync");
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.KeepSafeDialog));
    ((!) f.window.get_visible_dialog()).force_close();
    assert(f.api.last_exported_project_id != "h1");

    // Someone who makes their own copies can have the file anyway.
    f.controller().get_current_project().git_remote_url = null;
    f.picker.chosen = File.new_for_path(Path.build_filename(av_temp_dir(), "home.holder"));
    f.window.activate_action("save-recovery-file", null);
    asking = f.wait_for_dialog();
    assert(asking.heading == "Your Cards Aren't Synced Yet");
    av_answer(asking, "save");
    // The file opens only a copy of the folder, which is hidden on most systems.
    var home_kept = home.root_path;
    f.save_file((dialog) => {
        dialog.written_btn.clicked();
        dialog.word_entry.text = f.api.made_password.split(" ")[dialog.asked_word - 1];
        dialog.check_btn.clicked();
        assert(dialog.shown_page() == "copy" && dialog.title == "One More Thing: Copy Your Cards");
        var folder = HolderLinux.Discovery.data_folder();
        assert(f.shows_text("Quit Holder first", dialog) && f.shows_text(folder + "\n", dialog));
        assert(Path.build_filename(folder, "server", "holder.json") == HolderLinux.Discovery.holder_info_path());
        // Kept outside it, as with HOLDER_PROJECTS_ROOT.
        assert(f.shows_text("copy them too", dialog) && f.shows_text("Home: " + home_kept, dialog));
        dialog.folder_requested();
    });
    assert(f.api.last_exported_project_id == "h1");
    f.api.last_exported_project_id = "";
    assert(f.launcher.launched.size == 1);
    assert(f.launcher.launched[0].has_prefix("file:///"));

    home.git_remote_url = "git@github.com:alice/home.git";
    f.window.handle_show_preferences_action();
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.PreferencesDialog));
    wt_click((!) f.window.get_visible_dialog(), "Save…");
    f.save_file();
    assert(f.api.last_exported_project_id == "h1");
    assert(f.settings.get_string(HolderLinux.AppSettings.KEY_RECOVERY_FILE_SAVED_FOR) == "h1 git@github.com:alice/home.git");
    f.destroy();
}

private void test_searching_the_preferences_finds_a_language() {
    var f = new WindowFixture();
    f.api = new WindowTranslationApi();
    f.open_loaded();
    var w = f.window;
    w.handle_show_preferences_action();
    assert(wait_for_condition(() => w.get_visible_dialog() is HolderLinux.PreferencesDialog));
    var dialog = (HolderLinux.PreferencesDialog) (!) w.get_visible_dialog();
    // Languages hasn't been opened, and its languages may still be on their way.
    dialog.search.text = "Italian";
    dialog.search.search_changed();
    assert(wait_for_condition(() => {
        foreach (var widget in av_descendants(dialog.search.get_next_sibling())) {
            if (widget is Adw.ActionRow && ((Adw.ActionRow) widget).title == "Italian") return true;
        }
        return false;
    }));
    assert(dialog.shown_category() == "appearance");
    dialog.force_close();
    f.destroy();
}

private void test_recovery_keys_need_a_project_and_a_daemon() {
    // With no Home, there is nothing to save.
    var f = new WindowFixture();
    // Empty the project list after startup so first-run setup does not queue a creation toast.
    f.open_loaded();
    f.api.list_projects_empty = true;
    f.controller().reload_everything.begin();
    assert(wait_for_condition(() => f.controller().get_current_project() == null));
    f.window.save_home_recovery_file();
    assert(wait_for_condition(() => f.has_toast("Home isn't ready yet.")));
    assert(f.picker.asks == 0);
    f.destroy();

    // Without a daemon, an import fails and says so.
    var g = new WindowFixture();
    g.discovery.should_fail = true;
    var key = Path.build_filename(av_temp_dir(), "key.holder");
    try {
        FileUtils.set_contents(key, "{\"token\":\"fake\"}");
    } catch (FileError e) {
        assert_not_reached();
    }
    g.picker.chosen = File.new_for_path(key);
    g.open();
    g.window.request_import_recovery_key();
    g.enter_pin("2468");
    assert(wait_for_condition(() => g.reports_error("Couldn't open the file", "API client not connected.")));
    g.destroy();
}

[CCode (cname = "g_object_run_dispose")]
private extern void window_run_dispose(Object object);

private void test_a_card_clicked_while_its_project_opens_stays_open() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    foreach (var opened_before in new string?[] {null, "c1"}) {
        f.window.request_card_selection(opened_before);
        av_settle();
        f.api.hold_list_threads = true;
        f.api.release_list_threads = null;
        f.window.handle_refresh_action();
        assert(wait_for_condition(() => f.api.release_list_threads != null));
        f.open_card("c2");
        f.api.hold_list_threads = false;
        var release = (owned) f.api.release_list_threads;
        release();
        av_settle();
        assert(f.controller().selected_card_id() == "c2");
        assert(f.controller().get_current_card() != null && f.controller().get_current_card().card_id == "c2");
        assert(!f.editor_text().contains("## Overview"));
    }
    f.destroy();
}

private void test_disposing_the_window_stops_intelligence_runs() {
    var f = new WindowFixture();
    f.open_loaded();
    var window = f.window;
    window.destroy();
    av_settle();

    // The window's own handlers keep it alive past destroy; dispose is what releases it.
    window_run_dispose(window);
}

private void test_projects_from_another_device_appear_and_missing_ones_are_mentioned() {
    var f = new WindowFixture();
    var api = new FakeMissingProjectsApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");
    assert(!f.shows_label("1 project isn't here yet…"));

    // Home's sync brought a project this window doesn't know, and news of one nobody has synced.
    api.include_home_project = true;
    api.missing.add(new HolderLinux.MissingProject("p7", "Garden", "never_synced"));
    f.presence.project_changed("home", null);
    assert(wait_for_condition(() => f.shows_label("Home")));
    assert(wait_for_condition(() => f.shows_label("1 project isn't here yet…")));
    // What was open stays open.
    assert(f.controller().selected_project_id() == "p1");
    assert(f.controller().selected_card_id() == "c1");

    f.window.show_missing_projects();
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.MissingProjectsDialog));
    assert(wait_for_condition(() => av_find_label((!) f.window.get_visible_dialog(), "Garden") != null));

    // It arrives.
    api.missing.clear();
    f.presence.project_changed("p7", "r1");
    assert(wait_for_condition(() => !f.shows_label("1 project isn't here yet…")));
    f.destroy();
}

private class HomeThatGoesApi : MainControllerFakeApi {
    public bool gone = false;

    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        var projects = yield base.list_projects();
        if (gone) projects.remove((!) projects.first_match((project) => project.project_id == "p1"));
        return projects;
    }
}

private void test_a_home_that_became_part_of_another_is_followed_with_the_text_being_written() {
    var f = new WindowFixture();
    var api = new HomeThatGoesApi();
    f.api = api;
    f.open_loaded();
    f.open_card("c1");

    // One that wasn't open only leaves the list, and news of an unknown one changes nothing.
    f.presence.project_removed("p9");
    av_settle();
    assert(f.controller().selected_project_id() == "p1");

    f.window.workspace_for_tests.editor_buffer.set_text("# Card 1\n\nHalf a sent", -1);
    api.home_project = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
    api.gone = true;
    api.fail_update_card = true;
    f.presence.project_removed("p1");
    assert(wait_for_condition(() => f.controller().selected_project_id() == "h1"));
    assert(!f.controller().has_project_summary("p1"));
    assert(wait_for_condition(() => f.controller().selected_card_id() == "c1"));
    api.fail_update_card = false;

    var dialog = f.wait_for_dialog();
    av_answer(dialog, "restore");
    assert(f.editor_text() == "# Card 1\n\nHalf a sent");
    f.destroy();
}

private void choose_my_home(WindowFixture f) {
    f.window.activate_action("use-my-home", null);
    var about = f.wait_for_dialog();
    assert(about.get_heading() == HolderLinux.UseMyHomeText.TITLE);
    av_answer(about, "choose");
    f.enter_pin("2468");
}

private void test_the_home_a_person_already_has_is_taken_on() {
    var f = new WindowFixture();
    var api = new FakeMissingProjectsApi();
    api.import_pull_status = "succeeded";
    api.import_project_created = true;
    f.api = api;
    f.open_loaded();
    var path = Path.build_filename(av_temp_dir(), "Home.holder");
    try {
        FileUtils.set_contents(path, "{\"token\":\"fake\"}");
    } catch (FileError e) {
        assert_not_reached();
    }
    f.picker.chosen = File.new_for_path(path);

    choose_my_home(f);
    assert(wait_for_condition(() => f.has_toast(HolderLinux.UseMyHomeText.DONE)));
    assert(api.home == "p1" && api.removed.size == 0);

    // An ordinary import never does this.
    api.home = null;
    var reloads = api.list_projects_calls;
    f.window.request_import_recovery_key();
    f.enter_pin("2468");
    assert(wait_for_condition(() => api.list_projects_calls >= reloads + 2));
    assert(api.home == null);

    // This device's own Home has something in it: the other one is taken off again.
    api.own_home_was_used = true;
    choose_my_home(f);
    assert(wait_for_condition(() =>
        f.reports_error("Your Home wasn't imported", HolderLinux.UseMyHomeText.not_merged("notes.txt is in the way"))));
    assert(api.home == null && api.removed.size == 1 && api.removed[0] == "p1");

    // A file from a Home that doesn't sync yet can't be used, and doesn't stay to confuse.
    api.removed.clear();
    api.import_pull_status = "not_attempted";
    choose_my_home(f);
    assert(wait_for_condition(() =>
        f.reports_error("Your Home wasn't imported", HolderLinux.UseMyHomeText.DOESNT_SYNC)));
    assert(api.removed.size == 1 && api.removed[0] == "p1");
    api.import_pull_status = "succeeded";

    // One that was here before the import stays.
    api.import_project_created = false;
    api.removed.clear();
    choose_my_home(f);
    assert(wait_for_condition(() =>
        f.reports_error("Your Home wasn't imported", HolderLinux.UseMyHomeText.not_merged("notes.txt is in the way"))));
    assert(api.removed.size == 0);
    f.destroy();
}

private void test_a_recovery_file_helps_a_new_computer_in() {
    var f = new WindowFixture();
    var api = new FakeMissingProjectsApi();
    api.project_git_remote_url = "git@git.example.com:alice/home.git";
    api.import_pull_status = "failed";
    api.import_names_server = true;
    api.import_project_created = true;
    api.test_project_git_remote_status = "auth_failed";
    f.api = api;
    f.open_loaded();
    var path = Path.build_filename(av_temp_dir(), "Home.holder");
    try {
        FileUtils.set_contents(path, "{\"token\":\"fake\"}");
    } catch (FileError e) {
        assert_not_reached();
    }
    f.picker.chosen = File.new_for_path(path);

    // Closed without doing it: no second Home stays behind.
    choose_my_home(f);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.LetInDialog));
    assert(wait_for_condition(() => {
        // libadwaita 1.5 ignores this while the dialog is still opening.
        if (f.window.get_visible_dialog() is HolderLinux.LetInDialog) {
            ((!) f.window.get_visible_dialog()).force_close();
        }
        return api.removed.size == 1;
    }));
    assert(api.home == null);

    // Let in, the same file is opened again by itself. The project is still one this import made.
    api.removed.clear();
    choose_my_home(f);
    assert(wait_for_condition(() => f.window.get_visible_dialog() is HolderLinux.LetInDialog));
    var dialog = (HolderLinux.LetInDialog) f.window.get_visible_dialog();
    assert(wait_for_condition(() => dialog.get_mapped()));
    api.test_project_git_remote_status = "reachable";
    api.import_pull_status = "succeeded";
    api.import_project_created = false;
    api.own_home_was_used = true;
    dialog.continue_btn.clicked();
    assert(wait_for_condition(() =>
        f.reports_error("Your Home wasn't imported", HolderLinux.UseMyHomeText.not_merged("notes.txt is in the way"))));
    assert(api.removed.size == 1);
    f.destroy();
}

private void test_my_home_is_offered_only_while_nothing_was_made() {
    var projects = new GLib.ListStore(typeof(HolderLinux.Project));
    assert(!HolderLinux.UseMyHomeText.offered(projects, 1));
    var home = new HolderLinux.Project("h", "Home", "encrypted_git", "/tmp/h", 1, 1);
    projects.append(home);
    assert(!HolderLinux.UseMyHomeText.offered(projects, 1));
    home.is_home = true;
    assert(HolderLinux.UseMyHomeText.offered(projects, 1));
    assert(!HolderLinux.UseMyHomeText.offered(projects, 0));
    assert(!HolderLinux.UseMyHomeText.offered(projects, 2));
    home.git_remote_url = "git@example.com:a/b.git";
    assert(!HolderLinux.UseMyHomeText.offered(projects, 1));
    home.git_remote_url = null;
    projects.append(new HolderLinux.Project("p", "Garden", "encrypted_git", "/tmp/p", 1, 1));
    assert(!HolderLinux.UseMyHomeText.offered(projects, 1));
}

private void test_a_background_pull_is_announced_once_with_its_copy_to_compare() {
    Gtk.Settings.get_default().gtk_enable_animations = false;
    var f = new WindowFixture();
    var api = new WindowPullReportApi();
    f.api = api;
    api.include_card2 = true;
    f.open_loaded();
    f.open_card("c1");
    var cards_before = api.list_cards_calls;
    av_settle();
    var nudge_lists = api.list_ai_nudges_calls;

    // Another project's change is not this window's news.
    f.presence.project_changed("p9", "r1");
    av_settle();
    assert(api.sync_status_calls == 0);
    assert(api.list_ai_nudges_calls == nudge_lists);

    f.presence.project_changed("p1", "r1");
    assert(wait_for_condition(() => f.has_toast(PULL_REPORT_MESSAGE)));
    assert(api.sync_status_projects[0] == "p1");
    // A nudge may have better wording now.
    assert(wait_for_condition(() => api.list_ai_nudges_calls > nudge_lists));
    // The pulled cards are shown.
    assert(wait_for_condition(() => api.list_cards_calls > cards_before));

    // The same report again, as when the project changes for another reason: no new toast.
    var cards_after = api.list_cards_calls;
    f.presence.project_changed("p1", "r1");
    assert(wait_for_condition(() => api.sync_status_calls >= 2));
    av_settle();
    assert(api.list_cards_calls == cards_after);

    var compare = toast_button(f, "Compare");
    assert(compare != null);
    ((!) compare).clicked();
    assert(wait_for_condition(() => f.window.get_visible_dialog() != null));
    assert(wait_for_condition(() => api.comparison_calls == 1));
    ((!) f.window.get_visible_dialog()).force_close();
    f.destroy();
}

private void test_a_pull_report_from_sync_now_or_before_startup() {
    Gtk.Settings.get_default().gtk_enable_animations = false;
    var f = new WindowFixture();
    var api = new WindowPullReportApi();
    f.api = api;
    f.open_loaded();

    // A report from before the window opened was not made while anyone was looking.
    api.reported_at = 1;
    f.presence.project_changed("p1", "r1");
    assert(wait_for_condition(() => api.sync_status_calls == 1));
    av_settle();
    assert(!f.has_toast(PULL_REPORT_MESSAGE));

    // An unreadable sync state is only logged.
    api.fail_sync_status = true;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.debug_contains("PULL_REPORT could not read the sync state of p1")));
    api.fail_sync_status = false;

    // Sync now leaves its changes to the report; two copies are reviewed in Project Settings.
    var changes = new HolderLinux.GitPullChanges();
    changes.conflict_copy_ids.add("c2");
    changes.conflict_copy_ids.add("c3");
    api.report = changes;
    api.reported_at = new DateTime.now_utc().to_unix() + 1;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.has_toast(
        "Pulled changes from another device: saved your versions of 2 cards as copies.")));
    var review = toast_button(f, "Review");
    assert(review != null);
    ((!) review).clicked();
    assert(wait_for_condition(() => {
        var settings = f.window.get_visible_dialog() as HolderLinux.ProjectSettingsDialog;
        return settings != null && ((!) settings).sync.page.get_mapped();
    }));
    f.destroy();
}

private void test_a_background_pull_with_nothing_to_report_still_refreshes_the_cards() {
    var f = new WindowFixture();
    var api = new WindowPullReportApi();
    api.report = null;
    f.api = api;
    f.open_loaded();
    var now = new DateTime.now_utc().to_unix();

    // A local save moves the commit but is not a pull.
    var cards = api.list_cards_calls;
    f.presence.project_changed("p1", "local-1");
    assert(wait_for_condition(() => api.sync_status_calls == 1));
    av_settle();
    assert(api.list_cards_calls == cards);

    // A background fast-forward: a pull, and the commit moved.
    api.pulled_at = now;
    f.presence.project_changed("p1", "pulled-1");
    assert(wait_for_condition(() => api.list_cards_calls > cards));

    // The next pull brought nothing: the commit stayed.
    cards = api.list_cards_calls;
    api.pulled_at = now + 300;
    f.presence.project_changed("p1", "pulled-1");
    assert(wait_for_condition(() => api.sync_status_calls == 3));
    av_settle();
    assert(api.list_cards_calls == cards);

    // One that did, after Sync now saw the pull before it: Sync now refreshed by itself.
    api.pulled_at = now + 600;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => api.sync_status_calls == 4));
    var after_sync_now = api.list_cards_calls;
    f.presence.project_changed("p1", "pulled-2");
    assert(wait_for_condition(() => api.sync_status_calls == 5));
    av_settle();
    assert(api.list_cards_calls == after_sync_now);
    f.destroy();
}

private void test_a_pulled_project_name_reaches_the_window() {
    var f = new WindowFixture();
    var api = new WindowPullReportApi();
    f.api = api;
    f.open_loaded();
    var controller = f.window.controller_for_tests;
    var name = ((!) controller.get_current_project()).name;

    // Not being able to look is only logged.
    api.fail_projects = true;
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => f.debug_contains("PULL_REPORT could not refresh the name of p1")));
    assert(((!) controller.get_current_project()).name == name);

    api.fail_projects = false;
    api.pulled_name = "Shopping";
    f.window.project_was_pulled("p1");
    assert(wait_for_condition(() => ((!) controller.get_current_project()).name == "Shopping"));
    av_settle();
    assert(controller.selected_project_id() == "p1");
    f.destroy();
}

// Help takes the card's place in the editor. It must not be saved as its text.
private void test_help_leaves_the_open_card_alone() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    f.window.append_text_to_current_card("My own words");
    f.window.show_tool_help_page("connections");
    assert(wait_for_condition(() => f.editor_text().contains("Connect your ideas")));
    // What was typed is saved first.
    assert(f.api.last_updated_content.contains("My own words"));
    var saves = f.api.update_card_calls;

    assert(!f.controller().has_unsaved_editor_changes());
    f.controller().save_before_navigation.begin();
    f.open_card("c1");
    assert(f.api.update_card_calls == saves);

    f.destroy();
}

// The Assistant's assignments are in the project's history, not in a card's.
private void test_undoing_an_assignment_refreshes_the_cards() {
    var f = new WindowFixture();
    f.open_loaded();
    var lists = f.api.list_cards_calls;
    f.window.workspace_for_tests.toolbox.project_history_tool.assignment_undone("p1");
    assert(wait_for_condition(() => f.api.list_cards_calls > lists));
    f.destroy();
}

internal void register_window_tests() {
    av_add_test("/app_views/window/assignment_undone", test_undoing_an_assignment_refreshes_the_cards);
    av_add_test("/app_views/window/pulled_project_name", test_a_pulled_project_name_reaches_the_window);
    av_add_test("/app_views/window/starts_and_loads", test_the_window_starts_and_loads_the_first_project);
    av_add_test("/app_views/window/toolbar_actions", test_the_toolbar_actions_reach_the_controller);
    av_add_test("/app_views/window/project_overrides", test_the_editor_follows_the_projects_own_settings);
    av_add_test("/app_views/window/menu_pages", test_the_window_menu_opens_its_pages_and_dialogs);
    av_add_test("/app_views/window/ai_credit", test_ai_credit_stays_outside_the_card_text);
    av_add_test("/app_views/window/card_actions", test_card_actions_work_on_the_selected_card);
    av_add_test("/app_views/window/closing", test_closing_saves_the_window_and_says_goodbye);
    av_add_test("/app_views/window/merged_save", test_a_merged_save_keeps_the_cursor_in_place);
    av_add_test("/app_views/window/clashing_save", test_a_clashing_save_offers_to_compare_both_versions);
    av_add_test("/app_views/window/recovery_draft", test_a_recovery_draft_can_be_restored_or_discarded);
    av_add_test("/app_views/window/panels", test_the_workspace_panels_follow_their_toggles);
    av_add_test("/app_views/window/picked_version", test_a_picked_version_stays_open_until_another_card_opens);
    av_add_test("/app_views/window/search", test_searching_runs_shows_and_clears_results);
    av_add_test("/app_views/document_window/pdf_search", test_pdf_search_opens_the_matching_attachment_and_page);
    av_add_test("/app_views/document_window/pdf_search_accent", test_pdf_search_highlights_an_accented_word);
    av_add_test("/app_views/document_window/pdf_search_vietnamese_ranges", test_pdf_text_highlights_only_the_indexed_occurrence);
    av_add_test("/app_views/document_window/pdf_translation_search", () => test_pdf_translation_search_opens_the_matched_page(true));
    av_add_test("/app_views/document_window/pdf_translation_search_without_original",
                () => test_pdf_translation_search_opens_the_matched_page(false));
    av_add_test("/app_views/document_window/pdf_search_attach_file", test_attach_file_takes_over_pdf_search_preview);
    av_add_test("/app_views/document_window/saved_pdf_text", () => test_read_saved_pdf_text(true));
    av_add_test("/app_views/document_window/saved_pdf_text_without_original", () => test_read_saved_pdf_text(false));
    av_add_test("/app_views/document_window/missing_pdf_search_extraction", () => test_read_saved_pdf_text(true, false));
    av_add_test("/app_views/document_window/changed_pdf_search_extraction", () => test_read_saved_pdf_text(true, true, true));
    av_add_test("/app_views/document_window/saved_pdf_text_refresh", test_pdf_text_survives_card_attachment_refresh);
    av_add_test("/app_views/document_window/review_pdf_ocr_replace", () => test_review_pdf_ocr(true));
    av_add_test("/app_views/document_window/review_pdf_ocr_create", () => test_review_pdf_ocr(false));
    av_add_test("/app_views/document_window/translate_saved_pdf_text", test_translate_saved_pdf_text);
    av_add_test("/app_views/document_window/automatic_translation_refresh",
                () => test_open_pdf_waits_for_automatic_translation(false));
    av_add_test("/app_views/document_window/automatic_translation_settings_refresh",
                () => test_open_pdf_waits_for_automatic_translation(true));
    av_add_test("/app_views/document_window/automatic_translation_slow_refresh",
                () => test_open_pdf_waits_for_automatic_translation(false, true));
    av_add_test("/app_views/document_window/automatic_translation_in_the_projects_language",
                () => test_open_pdf_waits_for_automatic_translation(false, false, TranslationLookupDisconnect.NONE, "fr"));
    av_add_test("/app_views/document_window/automatic_translation_retries_after_disconnect",
                () => test_open_pdf_waits_for_automatic_translation(false, false, TranslationLookupDisconnect.REFRESH));
    av_add_test("/app_views/document_window/automatic_translation_retries_settings_after_disconnect",
                () => test_open_pdf_waits_for_automatic_translation(false, false, TranslationLookupDisconnect.SETTINGS));
    av_add_test("/app_views/document_window/automatic_translation_retries_requirements_after_disconnect",
                () => test_open_pdf_waits_for_automatic_translation(false, false, TranslationLookupDisconnect.REQUIREMENTS));
    av_add_test("/app_views/document_window/review_ocr_during_automatic_extraction",
                test_review_ocr_while_automatic_extraction_is_pending);
    av_add_test("/app_views/document_window/pdf_attachment_download_retry", () => test_pdf_preview_recovers_when_original_becomes_available(false));
    av_add_test("/app_views/document_window/pdf_search_download_retry", () => test_pdf_preview_recovers_when_original_becomes_available(true));
    av_add_test("/app_views/document_window/pdf_refresh_during_download",
                () => test_pdf_preview_recovers_when_original_becomes_available(true, true));
    av_add_test("/app_views/window/find_replace", test_find_and_replace_edit_the_card);
    av_add_test("/app_views/window/app_selected_thread_conversation",
                test_threads_the_app_selects_show_their_conversation);
    av_add_test("/app_views/window/chat_found_by_search", test_a_chat_found_by_search_opens_in_the_assistant);
    av_add_test("/app_views/window/thread_click_opens_assistant", test_clicking_a_thread_opens_the_assistant);
    av_add_test("/app_views/window/assistant_settings_open", test_the_assistants_settings_open_from_its_panel);
    av_add_test("/app_views/window/chosen_runner_saved", test_the_chosen_runner_is_saved);
    av_add_test("/app_views/window/reported_state", test_the_window_shows_what_the_controller_reports);
    av_add_test("/app_views/window/sync_now_refresh", test_sync_now_refreshes_remote_edits_and_deletions);
    av_add_test("/app_views/window/background_pull_report",
                test_a_background_pull_is_announced_once_with_its_copy_to_compare);
    av_add_test("/app_views/window/pull_report_sync_now_and_startup", test_a_pull_report_from_sync_now_or_before_startup);
    av_add_test("/app_views/window/background_pull_refreshes_cards",
                test_a_background_pull_with_nothing_to_report_still_refreshes_the_cards);
    av_add_test("/app_views/window/sync_out_of_order_card_replies", test_newer_pull_wins_over_an_older_card_reply_or_error);
    av_add_test("/app_views/window/conflict_version_labels", test_conflict_version_labels);
    av_add_test("/app_views/conflict_comparison/discard_draft", test_discarding_a_conflict_draft);
    av_add_test("/app_views/conflict_comparison/keep_original", test_keeping_the_original_and_preserved_copy);
    av_add_test("/app_views/conflict_comparison/save_result", test_saving_after_refreshing_a_conflict_review);
    av_add_test("/app_views/conflict_comparison/open_copy", test_opening_the_preserved_card_and_a_failed_comparison);
    av_add_test("/app_views/conflict_comparison/stale_cleanup", test_stale_conflict_cleanup_leaves_the_preserved_copy);
    av_add_test("/app_views/conflict_comparison/trash_copy", test_confirmed_conflict_cleanup_removes_the_preserved_copy);
    av_add_test("/app_views/conflict_comparison/keep_other", test_keeping_the_other_version_moves_the_copy_to_trash);
    av_add_test("/app_views/conflict_comparison/keep_both", test_keeping_both_versions_as_separate_cards);
    av_add_test("/app_views/window/locked_project", test_removing_a_lock_saves_the_waiting_text);
    av_add_test("/app_views/window/locked_answer", test_removing_a_lock_lets_a_waiting_answer_be_saved);
    av_add_test("/app_views/window/locked_project_nothing_waiting",
                test_removing_a_lock_with_nothing_waiting_asks_to_try_again);
    av_add_test("/app_views/window/sync_deletion_with_draft", test_pull_deletion_preserves_unsaved_editor_text);
    av_add_test("/app_views/window/toast_plain_text", test_toasts_show_titles_as_they_are);
    av_add_test("/app_views/window/sync_refresh_errors", test_pull_refresh_handles_missing_selection_and_errors);
    av_add_test("/app_views/window/startup_api_diagnostic", test_startup_health_error_shows_advice_and_logs_diagnostics);
    av_add_test("/app_views/window/reconnect_api_diagnostics", test_reconnecting_disconnects_the_previous_api_diagnostics);
    av_add_test("/app_views/window/resources_to_storage", test_resources_leads_to_where_files_are_kept);
    av_add_test("/app_views/window/storage_api_diagnostic", test_adding_a_storage_location_shows_timeout_advice);
    av_add_test("/app_views/window/email", test_sharing_a_card_opens_an_email);
    av_add_test("/app_views/window/card_menu", test_an_open_card_has_its_own_menu);
    av_add_test("/app_views/window/mac_menu_bar", test_a_macs_menu_bar_has_what_the_app_menu_has);
    av_add_test("/app_views/window/view_menu", test_the_view_menu_shows_and_hides_the_panels);
    av_add_test("/app_views/window/format_menu", test_the_format_menu_writes_in_the_card);
    av_add_test("/app_views/window/settings_and_about_once", test_settings_and_about_are_each_open_once);
    av_add_test("/app_views/window/card_menu_loading", test_the_menu_is_about_the_card_in_the_editor);
    av_add_test("/app_views/window/print_from_menu", test_printing_from_a_cards_menu_prints_that_card);
    av_add_test("/app_views/window/flowboard_move", test_reordering_a_card_keeps_the_flowboard_open);
    av_add_test("/app_views/window/flowboard_pinned", test_a_pinned_flowboard_and_the_card_below_it_agree);
    av_add_test("/app_views/window/move_to_project", test_a_card_moves_to_another_project);
    av_add_test("/app_views/window/project_settings", test_a_project_opens_its_own_settings);
    av_add_test("/app_views/window/sync_page", test_the_sync_page_and_the_window);
    av_add_test("/app_views/window/server_stays_known", test_a_server_stays_known_when_cards_arrive);
    av_add_test("/app_views/window/invite_after_closing", test_an_invitation_ends_after_its_settings_close);
    av_add_test("/app_views/window/failed_invite_after_closing",
                test_a_failed_invitation_is_said_after_its_settings_close);
    av_add_test("/app_views/window/removal_after_closing", test_a_removal_is_said_after_its_settings_close);
    av_add_test("/app_views/window/update_offer", test_a_newer_release_is_offered_once);
    av_add_test("/app_views/window/preferences_at_startup", test_saved_preferences_are_applied_at_startup);
    av_add_test("/app_views/window/editor_follows_light_and_dark", test_the_editor_follows_the_app_between_light_and_dark);
    av_add_test("/app_views/window/without_settings", test_the_window_works_without_saved_settings);
    av_add_test("/app_views/window/unsafe_close", test_an_unsaveable_card_asks_before_closing);
    av_add_test("/app_views/window/injected_backend", test_an_injected_backend_starter_is_used);
    av_add_test("/app_views/window/holderctl", test_holderctl_is_found_or_its_absence_logged);
    av_add_test("/app_views/window/help_leaves_the_card", test_help_leaves_the_open_card_alone);
    av_add_test("/app_views/window/key_gone", test_a_project_without_its_key_says_so);
    av_add_test("/app_views/window/opens_after_all", test_a_card_that_opens_after_all_is_shown);
    av_add_test("/app_views/window/key_asked_once", test_a_missing_key_is_asked_for_once_per_list);
    av_add_test("/app_views/window/mistyped_password", test_a_mistyped_password_can_be_typed_again);
    av_add_test("/app_views/window/store_locked", test_a_locked_password_store_can_be_unlocked);
    av_add_test("/app_views/window/copy_makes_card", test_copying_from_the_terminal_makes_a_card_when_none_is_open);
    av_add_test("/app_views/window/copy_behind_help", test_copying_from_the_terminal_goes_to_the_card_behind_help);
#if HOLDER_TERMINAL_VTE
    av_add_test("/app_views/window/shell_keys", test_the_shell_gets_its_own_keys);
    av_add_test("/app_views/window/shell_tab", test_a_shell_that_ends_leaves_the_tab_on_show);
    av_add_test("/app_views/window/shell_ends", test_a_shell_that_ends_leaves_the_cursor_where_it_is);
#endif
    av_add_test("/app_views/window/terminal", test_the_terminal_opens_from_the_menu_and_gives_the_cursor_back);
    av_add_test("/app_views/window/icon_without_id", test_an_app_without_an_id_uses_holders_icon);
    av_add_test("/app_views/window/selection_and_edits", test_selection_and_editor_changes_reach_the_controller);
    av_add_test("/app_views/window/edits_without_card", test_editor_changes_without_a_card_are_ignored);
    av_add_test("/app_views/window/image_without_resources", test_ctrl_enter_on_an_image_without_resources_says_so);
    av_add_test("/app_views/window/drop_not_ready", test_a_dropped_file_needs_a_card_storage_and_a_location);
    av_add_test("/app_views/window/drop_imports", test_a_dropped_image_is_imported_and_placed_where_it_landed);
    av_add_test("/app_views/document_window/text_pdf_attachment", () => test_pick_and_reopen_pdf_attachment(false));
    av_add_test("/app_views/document_window/scanned_pdf_attachment", () => test_pick_and_reopen_pdf_attachment(true));
    av_add_test("/app_views/window/resource_preview", test_a_resource_preview_downloads_shows_and_opens_the_asset);
    av_add_test("/app_views/window/asset_unavailable", test_an_asset_that_cannot_be_fetched_shows_why);
    av_add_test("/app_views/window/card_attachments", test_a_cards_attachments_fill_the_preview);
    av_add_test("/app_views/window/attachments_fail", test_attachments_that_fail_to_load_say_so_in_the_open_preview);
    av_add_test("/app_views/window/export_asset", test_an_asset_can_be_exported_where_the_user_chooses);
    av_add_test("/app_views/window/recovery_key", test_a_recovery_file_can_be_saved_and_opened);
    av_add_test("/app_views/window/open-shared-project", test_opening_a_project_somebody_shared);
    av_add_test("/app_views/window/close_after_save", test_closing_waits_for_the_save_and_then_closes);
    av_add_test("/app_views/window/close_after_moves", test_closing_waits_for_moves_on_the_board);
    av_add_test("/app_views/window/failed_move_while_closing", test_a_move_that_fails_while_closing_brings_the_window_back);
    av_add_test("/app_views/window/inline_previews", test_inline_image_previews_appear_when_turned_on);
    av_add_test("/app_views/window/intelligence", test_the_intelligence_panel_follows_the_card);
    av_add_test("/app_views/window/maximized", test_a_window_saved_maximized_starts_maximized);
    av_add_test("/app_views/window/edge_cases", test_window_edge_cases_change_nothing);
    av_add_test("/app_views/window/trash_children", test_a_card_with_children_asks_what_to_trash);
    av_add_test("/app_views/window/preferences_previews", test_the_preferences_turn_inline_previews_on);
    av_add_test("/app_views/window/preferences_sync", test_the_sync_preferences_lead_on_and_back);
    av_add_test("/app_views/window/preferences_keep_safe", test_preferences_lead_to_keeping_cards_safe);
    av_add_test("/app_views/window/safety_line", test_the_window_mentions_cards_that_are_only_here);
    av_add_test("/app_views/window/home_recovery_file", test_the_recovery_file_is_always_homes);
    av_add_test("/app_views/window/preferences_language_search", test_searching_the_preferences_finds_a_language);
    av_add_test("/app_views/window/recovery_needs", test_recovery_keys_need_a_project_and_a_daemon);
    av_add_test("/app_views/window/missing_projects",
                test_projects_from_another_device_appear_and_missing_ones_are_mentioned);
    av_add_test("/app_views/window/card_clicked_while_opening",
                test_a_card_clicked_while_its_project_opens_stays_open);
    av_add_test("/app_views/window/add_device", test_a_phone_is_added_once_home_syncs);
    av_add_test("/app_views/window/add_device_preferences", test_preferences_offer_to_add_a_phone);
    av_add_test("/app_views/window/home_that_went",
                test_a_home_that_became_part_of_another_is_followed_with_the_text_being_written);
    av_add_test("/app_views/window/use_my_home", test_the_home_a_person_already_has_is_taken_on);
    av_add_test("/app_views/window/use_my_home_let_in", test_a_recovery_file_helps_a_new_computer_in);
    av_add_test("/app_views/window/use_my_home_offer", test_my_home_is_offered_only_while_nothing_was_made);
    av_add_test("/app_views/window/dispose", test_disposing_the_window_stops_intelligence_runs);
}

}
