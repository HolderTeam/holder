namespace HolderLinux {

// The terminals, along the bottom of the window.
internal class TerminalPanel : Object {
    public TerminalToolView terminals { get; private set; }
    public Gtk.Box widget { get; private set; }

    public signal void close_requested(bool had_cursor);

    public TerminalPanel(TerminalToolView terminals) {
        this.terminals = terminals;
        widget = new Gtk.Box(Gtk.Orientation.VERTICAL, 0) { visible = false };
        widget.update_property(Gtk.AccessibleProperty.LABEL, "Terminal panel", -1);

        var title = new Gtk.Label("Terminal") { xalign = 0, hexpand = true, margin_start = 6 };
        title.add_css_class("heading");
        var close = new Gtk.Button.from_icon_name("window-close-symbolic") { tooltip_text = "Hide the terminal" };
        close.add_css_class("flat");
        close.clicked.connect(() => { close_requested(true); });

        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0) {
            margin_top = 3, margin_bottom = 3, margin_start = 6, margin_end = 6
        };
        header.append(title);
        var actions = terminals.get_actions_widget();
        if (actions != null) header.append((!) actions);
        header.append(close);
        widget.append(header);
        widget.append(terminals.widget);
        terminals.last_closed.connect((had_cursor) => { close_requested(had_cursor); });
    }

    public bool has_cursor() {
        var root = widget.get_root();
        var focus = root != null ? ((!) root).get_focus() : null;
        return focus != null && (focus == widget || ((!) focus).is_ancestor(widget));
    }

    // The first time, this is also when a shell is started.
    public void set_shown(bool shown) {
        widget.set_visible(shown);
        if (shown) terminals.open();
    }
}

}
