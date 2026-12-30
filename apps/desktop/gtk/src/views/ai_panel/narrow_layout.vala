namespace HolderLinux {

// The Intelligence panel can be 360 pixels wide, so its pages must not need more than that.
internal class NarrowLayout : Object {
    [CCode(cname = "gtk_style_context_add_provider_for_display", cheader_filename = "gtk/gtk.h")]
    private static extern void gtk_style_context_add_provider_for_display(
        Gdk.Display display,
        Gtk.StyleProvider provider,
        uint priority
    );

    private const string TABS_CLASS = "holder-narrow-tabs";
    private static bool styles_installed = false;

    // Puts the widgets on one line, or on more when they do not fit.
    public static Gtk.Widget wrapping_row(Gtk.Widget[] widgets) {
        var row = new Gtk.FlowBox() {
            selection_mode = Gtk.SelectionMode.NONE,
            column_spacing = 6,
            row_spacing = 6,
            halign = Gtk.Align.START
        };
        foreach (var widget in widgets) {
            widget.set_valign(Gtk.Align.CENTER);
            var cell = new Gtk.FlowBoxChild() { child = widget, focusable = false };
            // A hidden widget must not leave a gap.
            widget.bind_property("visible", cell, "visible", BindingFlags.SYNC_CREATE);
            row.append(cell);
        }
        return row;
    }

    // Shortens the chosen item to fit. The open list still shows the full names.
    public static void shorten_choice(Gtk.DropDown dropdown) {
        dropdown.set_list_factory(dropdown.get_factory());
        var factory = new Gtk.SignalListItemFactory();
        factory.setup.connect((item) => {
            ((Gtk.ListItem) item).set_child(new Gtk.Label("") {
                xalign = 0.0f, ellipsize = Pango.EllipsizeMode.END
            });
        });
        factory.bind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var text = ((Gtk.StringObject) list_item.get_item()).get_string();
            var label = (Gtk.Label) list_item.get_child();
            label.set_text(text);
            label.set_tooltip_text(text);
        });
        dropdown.set_factory(factory);
    }

    // GTK gives every tab a wide minimum: three of them are wider than the panel.
    public static void narrow_tabs(Gtk.StackSwitcher switcher) {
        switcher.add_css_class(TABS_CLASS);
        var display = Gdk.Display.get_default();
        if (styles_installed || display == null) return;
        var provider = new Gtk.CssProvider();
        provider.load_from_string("stackswitcher.%s > button { min-width: 0; }".printf(TABS_CLASS));
        gtk_style_context_add_provider_for_display(
            (!) display, provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        );
        styles_installed = true;
    }
}

}
