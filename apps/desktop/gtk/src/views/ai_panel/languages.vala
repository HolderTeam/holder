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
    private Gtk.MenuButton chooser;
    private Gtk.DropDown language;
    private Gtk.Button add;
    private Gtk.Label offer;
    private Gtk.Box support;
    private Gtk.Label connection_status;
    private Gee.ArrayList<string> codes = new Gee.ArrayList<string>();
    private string? selected;
    private string? requested;

    public Gtk.Box widget { get; private set; }

    public IntelligenceLanguagesView() {
        widget = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        widget.map.connect(() => set_active(true));
        widget.unmap.connect(() => set_active(false));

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
                    } else if (pack.target_language == "en") {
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
            if (catalog.error == null) translations_updated(catalog.packs);
            poll_seconds = translations.installing() && catalog.error != null
                ? uint.min(2 * poll_seconds, MAX_POLL_SECONDS) : 1;
            schedule_poll();
        }
        rebuild_choices();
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
            var features = pending_bytes(scan) > 0 && pending_bytes(translation) > 0
                ? "Read scans and translate to English"
                : (pending_bytes(scan) > 0 ? "Read text in scans" : "Translate to English");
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
            support.append(label("Translate to English — " + status(translations, model)));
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
