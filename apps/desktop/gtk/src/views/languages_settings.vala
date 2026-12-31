namespace HolderLinux {

// The languages Holder translates and reads scans in. It outlives the Preferences dialog, and follows
// a download to its end, as a document may be waiting for it.
internal class LanguagesSettings : Object {
    private const uint MAX_POLL_SECONDS = 30;

    private class Catalog : Object {
        public LanguagePackKind kind;
        public Gee.HashMap<string, LanguagePackState> packs = new Gee.HashMap<string, LanguagePackState>();
        public string? error;
        public string? installing_id;
        public bool requesting;
        public uint generation;

        public Catalog(LanguagePackKind kind) {
            this.kind = kind;
        }

        // Scans in other languages need no download.
        public bool may_have(string code) {
            return kind != LanguagePackKind.OCR || code == "de";
        }

        public bool installing() {
            foreach (var pack in packs.values) {
                if (pack.status == "installing") return true;
            }
            return false;
        }
    }

    private Catalog scans = new Catalog(LanguagePackKind.OCR);
    private Catalog translations = new Catalog(LanguagePackKind.TRANSLATION);
    private ILanguagePackApi? api;
    private uint poll = 0;
    private uint poll_seconds = 1;
    private bool active;
    internal signal void translations_updated(Gee.Map<string, LanguagePackState> packs);
    internal signal void automatic_translation_settings_changed();
    private Adw.PreferencesGroup translation = new Adw.PreferencesGroup() { title = "Translation", visible = false };
    private Adw.ComboRow primary_row = new Adw.ComboRow() {
        title = "Primary language", subtitle = "Translate documents into this language.", visible = false
    };
    internal Adw.SwitchRow gpu_row { get; private set; }
    private LanguageGroup languages = new LanguageGroup();
    private PrimaryTranslationSettings? primary_settings;
    private bool setting_primary;
    private bool loading_primary;
    private bool rebuilding_primary;
    private bool showing_gpu;
    private bool loading_gpu;
    private string? requested;
    private string shown_rows = "";
    private Project[] projects = {};
    private Adw.ActionRow[] own_rows = {};
    // To see what a project has differently.
    internal signal void overrides_requested(string project_id);

    // Lent to the Preferences dialog while that is open.
    public Adw.PreferencesPage page { get; private set; }
    // The GPU can only be used for translation on some platforms.
    public bool offers_gpu { get; set; default = false; }
    internal signal void failed(string message);
    // The person asked for a language, and this row adds it.
    internal signal void language_found(Gtk.Widget row);
    // There are other rows than before, so a search has to look again.
    internal signal void rows_changed();

    // One language, whatever has to be downloaded for it. People ask for German, not for German scans
    // and German translation.
    private class LanguageRow : Adw.ActionRow {
        public string code { get; private set; }
        private Gtk.Button add = new Gtk.Button() { valign = Gtk.Align.CENTER };
        public signal void wanted(string code);

        public LanguageRow(string code) {
            this.code = code;
            use_markup = false;
            add.clicked.connect(() => wanted(this.code));
            add_suffix(add);
        }

        public void show_language(string name, Catalog[] catalogs) {
            title = name;
            int64 missing = 0;
            int64 received = 0;
            int64 coming = 0;
            var ready = false;
            var downloading = false;
            var can_add = true;
            string? failure = null;
            // Something that isn't listed may only be missing because the list didn't load.
            var unsure = false;
            foreach (var catalog in catalogs) {
                var pack = catalog.packs[code];
                if (pack == null) {
                    unsure = unsure || (catalog.error != null && catalog.may_have(code));
                    continue;
                }
                var requested = catalog.installing_id == pack.id;
                if (requested || pack.status == "installing") {
                    downloading = true;
                    received += pack.received_bytes.clamp(0, pack.download_bytes);
                    coming += pack.download_bytes;
                } else if (pack.status == "installed") {
                    ready = true;
                } else {
                    missing += pack.download_bytes;
                    can_add = can_add && catalog.installing_id == null;
                    if (pack.status == "failed") failure = pack.failure ?? "Download failed";
                }
            }
            add.label = failure != null ? "Try Again" : "Add";
            add.update_property(Gtk.AccessibleProperty.LABEL, "%s %s".printf(add.label, name), -1);
            add.visible = !downloading && missing > 0;
            add.sensitive = can_add;
            if (downloading) {
                subtitle = received > 0 ? "Downloading… %d%%".printf((int) (100.0 * received / coming)) : "Downloading…";
            } else if (failure != null) {
                subtitle = (!) failure;
            } else if (missing > 0) {
                var size = GLib.format_size((uint64) missing);
                subtitle = ready ? "Partly added. %s more to download.".printf(size) : size;
            } else if (unsure) {
                subtitle = "Couldn't check whether it needs a download";
            } else {
                subtitle = "Ready";
            }
        }
    }

    private class LanguageGroup : Object {
        private const string DESCRIPTION =
            "Holder translates documents in these languages, on this computer. It can also read scans in English, " +
            "French and German.";
        public Adw.PreferencesGroup widget { get; private set; }
        public Gee.HashMap<string, LanguageRow> rows = new Gee.HashMap<string, LanguageRow>();
        public string order { get; private set; default = ""; }
        public signal void wanted(string code);

        public LanguageGroup() {
            widget = new Adw.PreferencesGroup() { title = "Languages", description = DESCRIPTION };
        }

        // Rows stay in place while a download reports its progress, so that they keep the focus.
        public void show_catalogs(Catalog[] catalogs, Gee.HashMap<string, string> names, string problem) {
            widget.description = problem != "" ? Markup.escape_text(problem) : DESCRIPTION;
            var codes = new Gee.ArrayList<string>();
            codes.add_all(names.keys);
            codes.sort((a, b) => names[a].collate(names[b]));
            var next_order = string.joinv(" ", codes.to_array());
            if (next_order != order) {
                order = next_order;
                foreach (var row in rows.values) widget.remove(row);
                rows.clear();
                foreach (var code in codes) {
                    var row = new LanguageRow(code);
                    row.wanted.connect(on_wanted);
                    rows[code] = row;
                    widget.add(row);
                }
            }
            foreach (var code in codes) rows[code].show_language(names[code], catalogs);
        }

        private void on_wanted(string code) {
            wanted(code);
        }
    }

    public LanguagesSettings() {
        page = new Adw.PreferencesPage() {
            name = "languages", title = "Languages", icon_name = "preferences-desktop-locale-symbolic"
        };
        page.map.connect(() => set_active(true));
        page.unmap.connect(() => set_active(false));

        primary_row.notify["selected"].connect(on_primary_selected);
        translation.add(primary_row);
        gpu_row = new Adw.SwitchRow() {
            title = "Translate with the GPU",
            subtitle = "Experimental. Reviewed PDF translations may be faster and make more mistakes. After a GPU failure, Holder uses the CPU until you turn this off and on again or restart.",
            visible = false
        };
        gpu_row.notify["active"].connect(on_gpu_switched);
        translation.add(gpu_row);
        page.add(translation);
        page.add(languages.widget);
        languages.wanted.connect(add_language);
        render();
    }

    // Everything Holder can do in it that it can't do yet.
    private void add_language(string code) {
        foreach (var catalog in new Catalog[] { scans, translations }) {
            var pack = catalog.packs[code];
            if (pack != null && (pack.status == "available" || pack.status == "failed")) {
                update.begin(catalog, pack);
            }
        }
    }

    private void on_primary_selected() {
        var settings = primary_settings;
        var index = primary_row.selected;
        if (!rebuilding_primary && !setting_primary && settings != null &&
            index < settings.supported_languages.length &&
            settings.supported_languages[index] != settings.language) {
            save_primary.begin(settings.supported_languages[index]);
        }
    }

    public void set_api_client(ILanguagePackApi? backend) {
        if (backend == api) return;
        api = backend;
        stop_polling();
        poll_seconds = 1;
        scans = new Catalog(LanguagePackKind.OCR);
        translations = new Catalog(LanguagePackKind.TRANSLATION);
        requested = null;
        primary_settings = null;
        setting_primary = false;
        loading_primary = false;
        loading_gpu = false;
        primary_row.visible = false;
        gpu_row.visible = false;
        translation.visible = false;
        render();
        if (active || page.get_root() != null) load();
    }

    internal void set_active(bool active) {
        this.active = active;
        refresh();
    }

    internal void find_language(string? code) {
        requested = code;
        render();
    }

    public void refresh() {
        if (active) load();
    }

    // Also for a page that isn't shown yet, so that a search finds what is in it.
    public void load() {
        if (api == null) return;
        if (!setting_primary && !loading_primary) load_primary.begin();
        if (offers_gpu && !loading_gpu && gpu_row.sensitive) load_gpu.begin();
        stop_polling();
        update.begin(scans);
        update.begin(translations);
    }

    private async void update(Catalog catalog, LanguagePackState? install = null) {
        var backend = api;
        if (backend == null || catalog.installing_id != null || (catalog.requesting && install == null)) return;
        // A user install supersedes a pending progress poll. Its older snapshot
        // must never put the newly requested language back in Available.
        var generation = ++catalog.generation;
        var was_installing = catalog.installing();
        catalog.requesting = true;
        catalog.installing_id = install?.id;
        render();
        try {
            if (install != null) {
                var pack = yield backend.install_language_pack(catalog.kind, install.id);
                catalog.packs[catalog == scans ? "de" : install.source_language] = pack;
            } else {
                var entries = yield backend.list_language_packs(catalog.kind);
                if (catalog.generation != generation) return;
                catalog.packs.clear();
                foreach (var pack in entries) {
                    if (catalog.kind == LanguagePackKind.OCR) {
                        if (pack.id == "deu") catalog.packs["de"] = pack;
                    } else {
                        catalog.packs[pack.source_language] = pack;
                    }
                }
            }
            catalog.error = null;
        } catch (Error e) {
            if (catalog.generation != generation) return;
            catalog.error = e.message;
        }
        catalog.requesting = false;
        catalog.installing_id = null;
        if (catalog != scans && catalog != translations) return;
        if (catalog == translations) {
            if (catalog.error == null) {
                var english = new Gee.HashMap<string, LanguagePackState>();
                foreach (var pack in catalog.packs.values) {
                    if (pack.target_language == "en") english[pack.source_language] = pack;
                }
                translations_updated(english);
                if ((was_installing || install != null) && !catalog.installing())
                    automatic_translation_settings_changed();
            }
            poll_seconds = translations.installing() && catalog.error != null
                ? uint.min(2 * poll_seconds, MAX_POLL_SECONDS) : 1;
            schedule_poll();
        }
        render();
    }

    private async void load_primary() {
        var backend = api as IPrimaryTranslationApi;
        if (backend == null) return;
        loading_primary = true;
        try {
            var settings = yield backend.get_primary_translation_settings();
            if (backend == (api as IPrimaryTranslationApi)) show_primary(settings);
        } catch (Error e) {
            // Older daemons can still manage their language packs.
            debug("Could not load the Primary language: %s", e.message);
        }
        if (backend == (api as IPrimaryTranslationApi)) loading_primary = false;
    }

    private async void save_primary(string language) {
        var backend = api as IPrimaryTranslationApi;
        if (backend == null) return;
        setting_primary = true;
        primary_row.sensitive = false;
        try {
            var saved = yield backend.set_primary_translation_language(language);
            if (backend == (api as IPrimaryTranslationApi)) {
                show_primary(saved);
                automatic_translation_settings_changed();
            }
        } catch (Error e) {
            if (backend == (api as IPrimaryTranslationApi)) {
                if (primary_settings != null) show_primary(primary_settings);
                failed("Could not save the primary language. " + e.message);
            }
        }
        if (backend == (api as IPrimaryTranslationApi)) {
            setting_primary = false;
            primary_row.sensitive = true;
        }
    }

    private void show_primary(PrimaryTranslationSettings settings) {
        primary_settings = settings;
        rebuilding_primary = true;
        var names = new Gtk.StringList(null);
        uint selected_index = 0;
        for (int i = 0; i < settings.supported_languages.length; i++) {
            var code = settings.supported_languages[i];
            names.append(target_name(code));
            if (code == settings.language) selected_index = i;
        }
        primary_row.model = names;
        primary_row.selected = selected_index;
        primary_row.visible = true;
        translation.visible = true;
        rebuilding_primary = false;
        show_own_languages();
        note_rows();
    }

    internal void show_projects(Project[] projects) {
        this.projects = projects;
        show_own_languages();
    }

    // The projects with a language of their own, right below the primary language.
    private void show_own_languages() {
        foreach (var row in own_rows) translation.remove(row);
        own_rows = {};
        if (primary_settings == null) return;
        foreach (var project in projects) {
            var own = ((!) primary_settings).own_language(project.project_id);
            if (own == null) continue;
            var row = new ProjectOverrideRow(project, target_name((!) own));
            row.activated.connect(on_own_activated);
            translation.add(row);
            own_rows += row;
        }
        // Rows can only be added at the end.
        translation.remove(gpu_row);
        translation.add(gpu_row);
    }

    private void on_own_activated(Adw.ActionRow row) {
        overrides_requested(((ProjectOverrideRow) row).project_id);
    }

    private async void load_gpu() {
        var backend = api as ITranslationGpuApi;
        if (backend == null) return;
        loading_gpu = true;
        try {
            var settings = yield backend.get_translation_gpu_settings();
            if (backend == (api as ITranslationGpuApi) && gpu_row.sensitive) {
                show_gpu(settings.enabled);
                gpu_row.visible = settings.available;
                translation.visible = primary_row.visible || gpu_row.visible;
                note_rows();
            }
        } catch (Error e) {
            debug("Could not load the GPU translation preference: %s", e.message);
        }
        if (backend == (api as ITranslationGpuApi)) loading_gpu = false;
    }

    private void on_gpu_switched() {
        if (!showing_gpu) save_gpu.begin(gpu_row.active);
    }

    private async void save_gpu(bool enabled) {
        var backend = api as ITranslationGpuApi;
        if (backend == null) return;
        gpu_row.sensitive = false;
        try {
            var saved = yield backend.set_translation_gpu_enabled(enabled);
            if (backend == (api as ITranslationGpuApi)) show_gpu(saved.enabled);
        } catch (Error e) {
            if (backend == (api as ITranslationGpuApi)) {
                show_gpu(!enabled);
                failed("Could not save the GPU translation preference.");
            }
        }
        gpu_row.sensitive = true;
    }

    private void show_gpu(bool enabled) {
        showing_gpu = true;
        gpu_row.active = enabled;
        showing_gpu = false;
    }

    private string target_name(string code) {
        switch (code) {
        case "en":
        case "fr": return PrimaryTranslationSettings.name_of(code);
        default: return translations.packs[code]?.source_name ?? code;
        }
    }

    private void schedule_poll() {
        if (poll != 0 || !translations.installing()) return;
        poll = Timeout.add_seconds(poll_seconds, () => {
            poll = 0;
            update.begin(translations);
            return Source.REMOVE;
        });
    }

    private void stop_polling() {
        if (poll != 0) {
            Source.remove(poll);
            poll = 0;
        }
    }

    private string name_for(string code) {
        return translations.packs[code]?.source_name ?? "German";
    }

    private void render() {
        var names = new Gee.HashMap<string, string>();
        foreach (var code in translations.packs.keys) names[code] = name_for(code);
        foreach (var code in scans.packs.keys) names[code] = name_for(code);
        var problem = problem_with(translations);
        if (problem == "") problem = problem_with(scans);
        languages.show_catalogs({ scans, translations }, names, problem);
        note_rows();
        if (requested != null && languages.rows.has_key((!) requested)) {
            var row = languages.rows[(!) requested];
            requested = null;
            language_found(row);
        }
    }

    private void note_rows() {
        var rows = "%s|%s|%s".printf(primary_row.visible.to_string(), gpu_row.visible.to_string(),
                                    languages.order + "|%d".printf(own_rows.length));
        if (rows == shown_rows) return;
        shown_rows = rows;
        rows_changed();
    }

    private string problem_with(Catalog catalog) {
        if (api == null) return "Languages appear here once Holder is connected.";
        if (catalog.error == null) return "";
        return catalog.installing() ? "Couldn’t check download progress. Retrying…" : (!) catalog.error;
    }
}

}
