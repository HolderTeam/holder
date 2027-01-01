namespace HolderLinux {

public class TerminalToolView : Object {
    public Gtk.Widget widget { get; private set; }
    public signal void debug_log_requested(string line);
    public signal void toast_requested(string message);
    public signal void copy_to_card_requested(string text);
    // The last tab was closed, or its program ended.
    public signal void last_closed(bool had_cursor);

    public TerminalToolView() {
        widget = build_disabled_view();
    }

    public Gtk.Widget? get_actions_widget() {
        return null;
    }

    public void open() {
    }

    public bool is_shell(Gtk.Widget? widget) {
        return false;
    }

    public void bind_context(Gtk.SingleSelection project_selection,
                             Gtk.SingleSelection card_selection) {
    }

    private Gtk.Widget build_disabled_view() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        box.set_margin_top(24);
        box.set_margin_bottom(24);
        box.set_margin_start(24);
        box.set_margin_end(24);
        box.set_vexpand(true);
        box.set_hexpand(true);

        var title = new Gtk.Label("Terminal is not available on Windows yet");
        title.add_css_class("title-4");
        title.set_halign(Gtk.Align.START);

        var detail = new Gtk.Label("This build was configured without a terminal backend.");
        detail.add_css_class("dim-label");
        detail.set_halign(Gtk.Align.START);

        box.append(title);
        box.append(detail);
        return box;
    }
}

}
