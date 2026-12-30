namespace HolderLinux {

// One quiet line below the cards, while losing this device could lose them. It can be put away.
public class SafetyLine : Gtk.Box {
    private SyncOverview overview;
    private Gtk.Label said;
    private uint looking = 0;
    internal Gtk.Button act_btn { get; private set; }
    internal Gtk.Button dismiss_btn { get; private set; }

    public signal void set_up_requested();
    public signal void recovery_file_requested();

    public SafetyLine(SyncOverview overview) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 0);
        this.overview = overview;
        append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
        var line = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) {
            margin_start = 12, margin_end = 6, margin_top = 3, margin_bottom = 3
        };
        said = new Gtk.Label("") { xalign = 0.0f, hexpand = true, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        said.add_css_class("dim-label");
        act_btn = new Gtk.Button() { valign = Gtk.Align.CENTER };
        act_btn.add_css_class("flat");
        act_btn.clicked.connect(act);
        dismiss_btn = new Gtk.Button.from_icon_name("window-close-symbolic") {
            valign = Gtk.Align.CENTER, tooltip_text = "Dismiss"
        };
        dismiss_btn.add_css_class("flat");
        dismiss_btn.clicked.connect(() => { this.overview.dismiss(); });
        line.append(said);
        line.append(act_btn);
        line.append(dismiss_btn);
        append(line);
        overview.changed.connect(render);
        map.connect(look_again);
        unmap.connect(stop_looking);
        render();
    }

    // The daemon syncs by itself and doesn't say so.
    private void look_again() {
        stop_looking();
        looking = Timeout.add(SyncOverview.look_again_ms, () => {
            overview.refresh.begin();
            return Source.CONTINUE;
        });
    }

    private void stop_looking() {
        if (looking != 0) Source.remove(looking);
        looking = 0;
    }

    private void act() {
        if (overview.gap() == SafetyGap.NO_RECOVERY_FILE) recovery_file_requested();
        else set_up_requested();
    }

    private void render() {
        var gap = overview.gap_to_mention();
        visible = gap != SafetyGap.NONE;
        if (!visible) return;
        said.label = overview.mention();
        act_btn.label = gap == SafetyGap.NO_RECOVERY_FILE ? "Save Recovery File…" : "Keep Them Safe…";
    }
}

}
