namespace HolderLinux {

// What this Holder is, and what somebody needs to find out why something is wrong.
public class AboutDialog : SettingsDialog {
    public const string TROUBLESHOOTING = "troubleshooting";

    private DebugLog log;
    private ITextClipboard clipboard;
    // Until it is loaded.
    private LocalInfoFlowController? info;
    private bool at_newest = true;
    private uint following = 0;
    private double last_place = 0;
    internal Gtk.ScrolledWindow log_scroll { get; private set; }
    internal Adw.ExpanderRow info_row { get; private set; }
    internal Gtk.Label info_text { get; private set; }
    internal Gtk.Button copy_info_btn { get; private set; }
    internal Gtk.Button copy_log_btn { get; private set; }
    internal Gtk.Button clear_log_btn { get; private set; }

    public AboutDialog(DebugLog log, LocalInfoFlowController info, ITextClipboard clipboard) {
        base("About Holder");
        this.log = log;
        this.clipboard = clipboard;
        this.info = info;
        // There is nothing to set here.
        search.visible = false;
        add_category(build_about_page(), "Version and licence");
        add_category(build_troubleshooting_page(), "When something is wrong");
    }

    private static Adw.PreferencesPage build_about_page() {
        var page = new Adw.PreferencesPage() { name = "about", title = "About", icon_name = "help-about-symbolic" };
        var logo = new Gtk.Picture.for_resource("/team/holder/Holder/assets/holder.jpg") {
            can_shrink = true, content_fit = Gtk.ContentFit.CONTAIN, alternative_text = "Holder"
        };
        var name = new Gtk.Label("Holder " + VERSION);
        name.add_css_class("title-1");
        var licence = new Gtk.Label("Free software, under the GNU General Public License, version 3.") {
            wrap = true, justify = Gtk.Justification.CENTER
        };
        var link = new Gtk.LinkButton.with_label("https://github.com/HolderTeam", "github.com/HolderTeam") {
            halign = Gtk.Align.CENTER
        };
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        box.append(new Adw.Clamp() { child = logo, maximum_size = 260, tightening_threshold = 260 });
        box.append(name);
        box.append(licence);
        box.append(link);
        var group = new Adw.PreferencesGroup();
        group.add(box);
        page.add(group);
        return page;
    }

    private Adw.PreferencesPage build_troubleshooting_page() {
        var page = new Adw.PreferencesPage() {
            name = TROUBLESHOOTING, title = "Troubleshooting", icon_name = "applications-engineering-symbolic"
        };
        page.map.connect(load_info_once);

        var this_holder = new Adw.PreferencesGroup() {
            title = "This Holder",
            description = "If you ask for help, copy this and send it along. It names your projects " +
                "and can have the address of your Git server, but has nothing from your cards."
        };
        info_row = new Adw.ExpanderRow() {
            use_markup = false, title = "Holder %s on %s".printf(VERSION, system_name()), subtitle = "Looking…"
        };
        copy_info_btn = new Gtk.Button.with_label("Copy") { valign = Gtk.Align.CENTER };
        copy_info_btn.clicked.connect(copy_info);
        info_row.add_suffix(copy_info_btn);
        info_text = new Gtk.Label("") {
            xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true,
            margin_top = 12, margin_bottom = 12, margin_start = 12, margin_end = 12
        };
        info_row.add_row(new Adw.PreferencesRow() { child = info_text, activatable = false });
        show_details("Its service hasn't answered yet.\n");
        this_holder.add(info_row);
        page.add(this_holder);

        var doing = new Adw.PreferencesGroup() {
            title = "What Holder Has Been Doing",
            description = "Since it started. The names of your cards and what you searched for can be in here, " +
                "so look it over before you send it to somebody."
        };
        var log_view = new Gtk.TextView.with_buffer(log.buffer) {
            editable = false, cursor_visible = false, wrap_mode = Gtk.WrapMode.WORD_CHAR,
            top_margin = 12, bottom_margin = 12, left_margin = 12, right_margin = 12
        };
        log_view.update_property(Gtk.AccessibleProperty.LABEL, "What Holder has been doing", -1);
        WindowsMonospace.apply(log_view);
        log_scroll = new Gtk.ScrolledWindow() {
            child = log_view, hscrollbar_policy = Gtk.PolicyType.NEVER, height_request = 360,
            overflow = Gtk.Overflow.HIDDEN
        };
        log_scroll.add_css_class("card");
        log_scroll.vadjustment.changed.connect(follow_newest);
        log_scroll.vadjustment.value_changed.connect(note_scrolling);
        doing.add(log_scroll);
        copy_log_btn = new Gtk.Button.with_label("Copy All");
        copy_log_btn.clicked.connect(copy_log);
        clear_log_btn = new Gtk.Button.with_label("Clear");
        clear_log_btn.clicked.connect(clear_log);
        var buttons = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) { margin_top = 12, halign = Gtk.Align.END };
        buttons.append(clear_log_btn);
        buttons.append(copy_log_btn);
        doing.add(buttons);
        page.add(doing);
        return page;
    }

    private static string system_name() {
        var pretty = Environment.get_os_info(OsInfoKey.PRETTY_NAME);
        if (pretty != null) return (!) pretty;
        // A Mac gives no more than "macOS".
        var name = Environment.get_os_info(OsInfoKey.NAME) ?? "an unknown system";
        string plist;
        try {
            FileUtils.get_contents("/System/Library/CoreServices/SystemVersion.plist", out plist);
        } catch (FileError e) {
            return name;
        }
        return "%s %s".printf(name, mac_version(plist)).strip();
    }

    internal static string mac_version(string plist) {
        MatchInfo match;
        if (!/<key>ProductVersion<\/key>\s*<string>([^<]*)<\/string>/.match(plist, 0, out match)) return "";
        return match.fetch(1) ?? "";
    }

    // Counting every project's cards is only worth it for somebody who looks.
    private void load_info_once() {
        if (info == null) return;
        var wanted = (!) info;
        info = null;
        load_info.begin(wanted);
    }

    private async void load_info(LocalInfoFlowController info) {
        var result = yield info.load();
        var details = result.markdown;
        switch (result.state) {
        case LocalInfoLoadState.SUCCESS:
            info_row.subtitle = "Its service is running.";
            break;
        case LocalInfoLoadState.NOT_CONNECTED:
            info_row.subtitle = "It isn't connected to its service.";
            details = "Not connected to the service.\n";
            break;
        case LocalInfoLoadState.FAILURE:
            info_row.subtitle = "Its service didn't answer.";
            details = "The service didn't answer: %s\n".printf(result.error_details);
            break;
        }
        show_details(details);
    }

    // What this program knows by itself comes first, and can be copied while the service is silent.
    private void show_details(string details) {
        info_text.label = "# Holder %s\n\n- System: `%s`\n- GTK: `%u.%u.%u`\n- libadwaita: `%u.%u.%u`\n\n%s".printf(
            VERSION, system_name(),
            Gtk.get_major_version(), Gtk.get_minor_version(), Gtk.get_micro_version(),
            Adw.get_major_version(), Adw.get_minor_version(), Adw.get_micro_version(),
            details
        ).strip();
    }

    private void copy_info() {
        clipboard.set_text(info_text.label);
        show_message("Copied.");
    }

    private void copy_log() {
        clipboard.set_text(log.text());
        show_message("Copied.");
    }

    private void clear_log() {
        log.clear();
    }

    // Stays at the newest line until somebody scrolls up. The view measures its lines bit by bit and
    // moves the scrollbar meanwhile, so this waits until it is done.
    private void follow_newest() {
        // When the view itself moves the place, it says so here first.
        last_place = log_scroll.vadjustment.value;
        if (at_newest && following == 0) following = Idle.add(go_to_newest, Priority.LOW);
    }

    private bool go_to_newest() {
        following = 0;
        if (at_newest) log_scroll.vadjustment.value = log_scroll.vadjustment.upper;
        return Source.REMOVE;
    }

    private void note_scrolling() {
        var place = log_scroll.vadjustment;
        // While the view is measured, only a place that goes up by itself is somebody scrolling.
        var went_up = place.value < last_place;
        last_place = place.value;
        if (following != 0 && !went_up) return;
        at_newest = place.value >= place.upper - place.page_size - 1;
    }
}

}
