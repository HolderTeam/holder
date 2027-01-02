namespace HolderLinux {

// The entries of a Mac's View menu that show or hide the window's panels. Each says what it will do.
internal class PanelMenu : Object {
    private class Entry : Object {
        public string panel;
        public string title;
        public Gtk.ToggleButton? button;
    }

    public GLib.Menu model { get; private set; default = new GLib.Menu(); }
    private Gee.ArrayList<Entry> entries = new Gee.ArrayList<Entry>();

    // A panel can be shown or hidden only while its button is there.
    public signal void availability_changed();

    public void add(string panel, string title, Gtk.ToggleButton? button = null) {
        entries.add(new Entry() { panel = panel, title = title, button = button });
        model.append_item(item(title, panel, button != null && ((!) button).active));
        if (button == null) return;
        ((!) button).toggled.connect((toggled) => { set_shown(panel, toggled.active); });
        ((!) button).notify["visible"].connect(() => { availability_changed(); });
    }

    public void set_shown(string panel, bool shown) {
        for (int i = 0; i < entries.size; i++) {
            if (entries[i].panel != panel) continue;
            model.remove(i);
            model.insert_item(i, item(entries[i].title, panel, shown));
        }
    }

    public void toggle(string panel) {
        foreach (var entry in entries) {
            if (entry.panel == panel && entry.button != null) entry.button.active = !entry.button.active;
        }
    }

    public string[] unavailable_actions() {
        string[] actions = {};
        foreach (var entry in entries) {
            if (entry.button != null && !entry.button.visible) actions += "toggle-" + entry.panel;
        }
        return actions;
    }

    private static GLib.MenuItem item(string title, string panel, bool shown) {
        return new GLib.MenuItem((shown ? "Hide " : "Show ") + title, "win.toggle-" + panel);
    }
}

}
