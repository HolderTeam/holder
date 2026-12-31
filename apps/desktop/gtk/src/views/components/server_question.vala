namespace HolderLinux {

// Asks whether to trust a server this device doesn't know. Its key stands by itself, as people compare it with a page.
public class ServerQuestion : Gtk.Box {
    private Gtk.Label key;
    internal Gtk.Button trust_btn { get; private set; }

    public signal void trusted();

    public ServerQuestion() {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 12);
        // Nothing may be added where it wraps.
        var attributes = new Pango.AttrList();
        attributes.insert(Pango.attr_insert_hyphens_new(false));
        attributes.insert(Pango.attr_scale_new(1.15));
        key = new Gtk.Label("") {
            selectable = true, wrap = true, wrap_mode = Pango.WrapMode.CHAR, attributes = attributes, xalign = 0.0f,
            hexpand = true, margin_top = 12, margin_bottom = 12, margin_start = 12, margin_end = 12
        };
        WindowsMonospace.apply_to_label(key);
        var key_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        key_box.add_css_class("card");
        key_box.append(key);
        trust_btn = new Gtk.Button.with_label("Trust This Server") { halign = Gtk.Align.START };
        trust_btn.clicked.connect(() => { trusted(); });
        append(key_box);
        append(new Gtk.Label(KeepSafeText.TRUST_IF) { xalign = 0.0f, wrap = true });
        append(trust_btn);
        ask(null);
    }

    // About no server, it's hidden.
    public void ask(ServerIdentity? server) {
        key.label = server != null ? ((!) server).fingerprint : "";
        visible = trust_btn.visible = server != null;
    }
}

}
