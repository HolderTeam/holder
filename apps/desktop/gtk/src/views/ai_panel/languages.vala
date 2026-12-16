namespace HolderLinux {

internal class IntelligenceLanguagesView : Object {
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
    private bool preview_visible;
    internal signal void translations_updated(Gee.Map<string, LanguagePackState> packs);
    internal signal void automatic_translation_settings_changed();
    private Gtk.MenuButton chooser;
    private Gtk.DropDown language;
    private Gtk.Button add;
    private Gtk.Label offer;
    private Gtk.Box support;
    private Gtk.Label connection_status;
    private Gee.ArrayList<string> codes = new Gee.ArrayList<string>();
    private string? selected;
    private string? requested;
    private Gtk.Box primary_row;
    private Gtk.DropDown primary_choice;
    private Gtk.Label primary_error;
    private PrimaryTranslationSettings? primary_settings;
    private bool setting_primary;
    private bool loading_primary;
    private bool rebuilding_primary;

    public Gtk.Box widget { get; private set; }

    public IntelligenceLanguagesView() {
        widget = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        widget.map.connect(() => set_active(true));
        widget.unmap.connect(() => set_active(false));

        primary_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8) { visible = false };
        var primary_label = label("Primary language");
        primary_choice = new Gtk.DropDown(null, null) { tooltip_text = "Primary language" };
        primary_choice.update_property(Gtk.AccessibleProperty.LABEL, "Primary language", -1);
        primary_choice.notify["selected"].connect(() => {
            var settings = primary_settings;
            var index = primary_choice.get_selected();
            if (!rebuilding_primary && !setting_primary && settings != null &&
                index < settings.supported_languages.length &&
                settings.supported_languages[index] != settings.language) {
                save_primary.begin(settings.supported_languages[index]);
            }
        });
        primary_row.append(primary_label);
        primary_row.append(primary_choice);
        primary_error = label("");
        primary_error.set_visible(false);

        chooser = new Gtk.MenuButton() { label = "Add languages", halign = Gtk.Align.START };
        var popover = new Gtk.Popover();
        var choices = new Gtk.Box(Gtk.Orientation.VERTICAL, 8) {
            margin_top = 8, margin_bottom = 8, margin_start = 8, margin_end = 8
        };
        language = new Gtk.DropDown(null, new Gtk.PropertyExpression(typeof(Gtk.StringObject), null, "string")) {
            enable_search = true, tooltip_text = "Language"
        };
        language.notify["selected"].connect(() => {
            var index = language.get_selected();
            if (index >= codes.size) return;
            selected = codes[(int) index];
            render();
        });
        offer = label("");
        add = new Gtk.Button();
        add.clicked.connect(() => {
            if (!add.sensitive || selected == null) return;
            chooser.popdown();
            var scan = scans.packs[selected];
            var translation = translations.packs[selected];
            if (pending_bytes(scan) > 0) update.begin(scans, scan);
            if (pending_bytes(translation) > 0) update.begin(translations, translation);
        });
        choices.append(language);
        choices.append(offer);
        choices.append(add);
        popover.set_child(choices);
        chooser.set_popover(popover);
        widget.append(chooser);
        connection_status = label("");
        widget.append(connection_status);
        support = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        widget.append(support);
        render();
    }

    public void set_api_client(ILanguagePackApi? backend) {
        if (backend == api) return;
        api = backend;
        stop_polling();
        poll_seconds = 1;
        scans = new Catalog(LanguagePackKind.OCR);
        translations = new Catalog(LanguagePackKind.TRANSLATION);
        selected = null;
        requested = null;
        primary_settings = null;
        setting_primary = false;
        loading_primary = false;
        if (primary_row.get_parent() != null) {
            widget.remove(primary_row);
            widget.remove(primary_error);
        }
        primary_error.set_visible(false);
        rebuild_choices();
        refresh();
    }

    internal void set_active(bool active) {
        this.active = active;
        if (active) refresh();
        else if (!preview_visible) stop_polling();
    }

    internal void set_preview_visible(bool visible) {
        preview_visible = visible;
        if (visible) schedule_poll();
        else if (!active) stop_polling();
    }

    internal void select_language(string? code) {
        requested = code;
        rebuild_choices();
    }

    public void refresh() {
        if (api == null || !active) return;
        if (!setting_primary && !loading_primary) load_primary.begin();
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
        rebuild_choices();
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
        primary_choice.set_sensitive(false);
        primary_error.set_visible(false);
        try {
            var saved = yield backend.set_primary_translation_language(language);
            if (backend == (api as IPrimaryTranslationApi)) {
                show_primary(saved);
                automatic_translation_settings_changed();
            }
        } catch (Error e) {
            if (backend == (api as IPrimaryTranslationApi)) {
                if (primary_settings != null) show_primary(primary_settings);
                primary_error.set_text("Could not save the Primary language. " + e.message);
                primary_error.set_visible(true);
            }
        }
        if (backend == (api as IPrimaryTranslationApi)) {
            setting_primary = false;
            primary_choice.set_sensitive(true);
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
        primary_choice.set_model(names);
        primary_choice.set_selected(selected_index);
        if (primary_row.get_parent() == null) {
            widget.insert_child_after(primary_row, chooser);
            widget.insert_child_after(primary_error, primary_row);
        }
        primary_row.set_visible(true);
        rebuilding_primary = false;
    }

    private string target_name(string code) {
        switch (code) {
        case "en": return "English";
        case "fr": return "French";
        default: return translations.packs[code]?.source_name ?? code;
        }
    }

    private void schedule_poll() {
        if (poll != 0 || (!active && !preview_visible) || !translations.installing()) return;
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

    private void rebuild_choices() {
        var available = new Gee.ArrayList<string>();
        available.add_all(translations.packs.keys);
        foreach (var code in scans.packs.keys) {
            if (!available.contains(code)) available.add(code);
        }
        available.sort((a, b) => name_for(a).collate(name_for(b)));
        if (requested != null && available.contains(requested)) {
            selected = requested;
            requested = null;
        }
        if (selected == null || !available.contains(selected)) {
            selected = available.is_empty ? null : available[0];
        }
        // Do not reset the user's search field on each download progress poll.
        var changed = codes.size != available.size;
        for (int i = 0; !changed && i < codes.size; i++) changed = codes[i] != available[i];
        if (changed) {
            var names = new Gtk.StringList(null);
            foreach (var code in available) names.append(name_for(code));
            codes = available;
            var choice = selected;
            language.set_model(names);
            selected = choice;
        }
        if (selected != null) language.set_selected(codes.index_of(selected));
        render();
    }

    private static int64 pending_bytes(LanguagePackState? pack) {
        return pack != null && (pack.status == "available" || pack.status == "failed") ? pack.download_bytes : 0;
    }

    private void render() {
        var scan = selected == null ? null : scans.packs[selected];
        var translation = selected == null ? null : translations.packs[selected];
        var bytes = pending_bytes(scan) + pending_bytes(translation);
        var downloading = scans.installing_id != null || translations.installing_id != null ||
                          translation?.status == "installing";
        var checking = (scans.requesting && scans.packs.is_empty) ||
                       (translations.requesting && translations.packs.is_empty);
        chooser.set_sensitive(api != null && !codes.is_empty);
        var name = selected == null ? "" : name_for(selected);
        add.set_label("Add %s".printf(name));
        add.set_sensitive(!downloading && !checking && bytes > 0);
        if (downloading) {
            offer.set_text("Downloading language support…");
        } else if (bytes > 0) {
            var target = target_name(translation?.target_language ?? "en");
            var features = pending_bytes(scan) > 0 && pending_bytes(translation) > 0
                ? "Read scans and translate to %s".printf(target)
                : (pending_bytes(scan) > 0 ? "Read text in scans" : "Translate to %s".printf(target));
            offer.set_text("%s\n%s download".printf(features, GLib.format_size((uint64) bytes)));
        } else {
            offer.set_text(checking ? "Checking language support…" : "Available support is installed.");
        }
        var error = translations.error ?? scans.error;
        connection_status.set_visible(error != null);
        connection_status.set_text(translations.installing() && translations.error != null
            ? "Couldn’t check download progress. Retrying…" : error ?? "");
        connection_status.set_tooltip_text(error);

        while (support.get_first_child() != null) support.remove(support.get_first_child());
        foreach (var code in codes) {
            var ocr = scans.packs[code];
            var model = translations.packs[code];
            if (code != selected && (ocr == null || ocr.status == "available") &&
                (model == null || model.status == "available")) continue;
            var title = label(name_for(code));
            title.add_css_class("heading");
            support.append(title);
            if (ocr != null) support.append(label("Read text in scans — " + status(scans, ocr)));
            support.append(label("Translate to %s — %s".printf(
                target_name(model?.target_language ?? "en"), status(translations, model))));
        }
    }

    private static string status(Catalog catalog, LanguagePackState? pack) {
        if (pack == null) return "Unavailable";
        if (catalog.installing_id == pack.id) return "Downloading…";
        switch (pack.status) {
        case "installed":
            return "Ready";
        case "installing":
            var percent = (int) (100.0 * pack.received_bytes.clamp(0, pack.download_bytes) / pack.download_bytes);
            return "Downloading… %d%%".printf(percent);
        case "failed":
            return pack.failure ?? "Download failed";
        default:
            return "Available";
        }
    }

    private static Gtk.Label label(string text) {
        return new Gtk.Label(text) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }
}

}
