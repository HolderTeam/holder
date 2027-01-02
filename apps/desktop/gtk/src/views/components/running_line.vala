namespace HolderLinux {

// One line below the cards while a script runs that isn't on show.
public class RunningLine : Gtk.Box {
    private ScriptRuns runs;
    private Gtk.Label said;
    private ScriptRuns.Running? named;
    internal Gtk.Button show_btn { get; private set; }
    // The script whose page is open.
    public string? on_show { get; set; }

    public signal void show_requested(ScriptRuns.Running running);

    public RunningLine(ScriptRuns runs) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 0);
        this.runs = runs;
        append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
        var line = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 9) {
            margin_start = 12, margin_end = 6, margin_top = 3, margin_bottom = 3
        };
        said = new Gtk.Label("") { xalign = 0.0f, hexpand = true, ellipsize = Pango.EllipsizeMode.END };
        said.add_css_class("dim-label");
        show_btn = new Gtk.Button.with_label("Show") { valign = Gtk.Align.CENTER };
        show_btn.add_css_class("flat");
        show_btn.clicked.connect(() => { if (named != null) show_requested((!) named); });
        line.append(new Gtk.Spinner() { spinning = true });
        line.append(said);
        line.append(show_btn);
        append(line);
        runs.changed.connect(render);
        notify["on-show"].connect(render);
        render();
    }

    private void render() {
        named = null;
        var others = 0;
        foreach (var running in runs.all) {
            if (running.card_id == on_show) continue;
            if (named == null) named = running;
            else others++;
        }
        visible = named != null;
        if (named == null) return;
        var title = ((!) named).title;
        if (others == 0) said.label = "%s is running".printf(title);
        else if (others == 1) said.label = "%s and another script are running".printf(title);
        else said.label = "%s and %d other scripts are running".printf(title, others);
    }
}

}
