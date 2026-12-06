namespace HolderLinux {

internal class IntelligenceLanguagesView : Object {
    private class Component : Object {
        public LanguagePackKind kind;
        public string id;
        public string title;
        public LanguagePackState? pack;
        public string? error;
        public bool requesting;
        public bool install_requested;

        public Component(LanguagePackKind kind, string id, string title) {
            this.kind = kind;
            this.id = id;
            this.title = title;
        }

        public bool needs_download() {
            return pack != null && (pack.status == "available" || pack.status == "failed");
        }

        public bool installing() {
            return pack != null && pack.status == "installing";
        }

        public int64 pending_bytes() {
            return needs_download() ? pack.download_bytes : 0;
        }
    }

    private Component scans = new Component(LanguagePackKind.OCR, "deu", "Read text in scans");
    private Component translation = new Component(LanguagePackKind.TRANSLATION, "de-en", "Translate to English");
    private ILanguagePackApi? api;
    private uint connection = 0;
    private uint poll = 0;
    private bool active;
    private Gtk.MenuButton chooser;
    private Gtk.Button add_german;
    private Gtk.Label offer;
    private Gtk.Box german_support;
    private Gtk.Label scan_status;
    private Gtk.Label translation_status;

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
        var german = label("German");
        german.add_css_class("heading");
        offer = label("");
        add_german = new Gtk.Button.with_label("Add German");
        add_german.clicked.connect(() => {
            chooser.popdown();
            install_german();
        });
        choices.append(german);
        choices.append(offer);
        choices.append(add_german);
        popover.set_child(choices);
        chooser.set_popover(popover);
        widget.append(chooser);

        german_support = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        var german_title = label("German");
        german_title.add_css_class("heading");
        german_support.append(german_title);
        scan_status = label("");
        translation_status = label("");
        german_support.append(scan_status);
        german_support.append(translation_status);
        widget.append(german_support);
        render();
    }

    public void set_api_client(ILanguagePackApi? backend) {
        if (backend == api) {
            return;
        }
        api = backend;
        connection++;
        stop_polling();
        scans = new Component(LanguagePackKind.OCR, "deu", "Read text in scans");
        translation = new Component(LanguagePackKind.TRANSLATION, "de-en", "Translate to English");
        render();
        refresh();
    }

    internal void set_active(bool active) {
        this.active = active;
        if (active) {
            refresh();
        } else {
            stop_polling();
        }
    }

    public void refresh() {
        if (api == null || !active) {
            return;
        }
        update.begin(scans);
        update.begin(translation);
    }

    private void install_german() {
        if (!add_german.get_sensitive()) {
            return;
        }
        if (scans.needs_download()) {
            update.begin(scans, true);
        }
        if (translation.needs_download()) {
            update.begin(translation, true);
        }
    }

    private async void update(Component component, bool install = false) {
        var backend = api;
        if (backend == null || component.requesting) {
            return;
        }
        var current_connection = connection;
        component.requesting = true;
        component.install_requested = install;
        component.error = null;
        render();
        try {
            if (install) {
                component.pack = yield backend.install_language_pack(component.kind, component.id);
            } else {
                component.pack = yield backend.get_language_pack(component.kind, component.id);
            }
        } catch (Error e) {
            component.error = e.message;
        }
        component.requesting = false;
        component.install_requested = false;
        if (connection != current_connection) {
            return;
        }
        render();
        schedule_poll();
    }

    private void schedule_poll() {
        if (poll != 0 || !active || !translation.installing() || translation.error != null) {
            return;
        }
        poll = Timeout.add_seconds(1, () => {
            poll = 0;
            update.begin(translation);
            return Source.REMOVE;
        });
    }

    private void stop_polling() {
        if (poll != 0) {
            Source.remove(poll);
            poll = 0;
        }
    }

    private void render() {
        var pending_bytes = scans.pending_bytes() + translation.pending_bytes();
        var downloading = scans.install_requested || translation.install_requested
            || (translation.installing() && translation.error == null);
        var checking = scans.requesting || translation.requesting;
        chooser.set_sensitive(api != null);
        if (downloading) {
            offer.set_text("Downloading German support…");
        } else if (checking) {
            offer.set_text("Checking German support…");
        } else if (pending_bytes > 0) {
            offer.set_text("%s download".printf(GLib.format_size((uint64) pending_bytes)));
        } else if (scans.error != null || translation.error != null) {
            offer.set_text("Refresh the Intelligence panel to check German support again.");
        } else if (scans.pack != null || translation.pack != null) {
            offer.set_text("Available German support is installed.");
        } else {
            offer.set_text("German support is unavailable.");
        }
        add_german.set_sensitive(!downloading && !checking && pending_bytes > 0);
        scan_status.set_text(component_status(scans));
        translation_status.set_text(component_status(translation));
        german_support.set_visible(api != null);
    }

    private static string component_status(Component component) {
        string status;
        var pack = component.pack;
        if (component.error != null) {
            status = component.error;
        } else if (component.install_requested) {
            status = "Downloading…";
        } else if (pack == null) {
            status = component.requesting ? "Checking…" : "Unavailable";
        } else {
            switch (pack.status) {
            case "installed":
                status = "Ready";
                break;
            case "installing":
                var percent = (int) (100.0 * pack.received_bytes.clamp(0, pack.download_bytes) / pack.download_bytes);
                status = "Downloading… %d%%".printf(percent);
                break;
            case "failed":
                status = pack.failure ?? "Download failed";
                break;
            default:
                status = "Available";
                break;
            }
        }
        return "%s — %s".printf(component.title, status);
    }

    private static Gtk.Label label(string text) {
        return new Gtk.Label(text) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }
}

}
