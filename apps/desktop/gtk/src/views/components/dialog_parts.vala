namespace HolderLinux {

// What the pages of a step-by-step dialog are made of.
namespace DialogParts {
    internal Gtk.Widget page(Gtk.Widget[] parts) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24, width_request = 292
        };
        foreach (var part in parts) box.append(part);
        return box;
    }

    // As tall as each step needs.
    internal Gtk.Widget view(Gtk.Stack pages) {
        var view = new Adw.ToolbarView() {
            content = new Gtk.ScrolledWindow() {
                child = new Adw.Clamp() { child = pages, maximum_size = 460 },
                hscrollbar_policy = Gtk.PolicyType.NEVER, propagate_natural_height = true
            }
        };
        view.add_top_bar(new Adw.HeaderBar());
        return view;
    }

    internal Gtk.Button main_button(string label) {
        var button = new Gtk.Button.with_label(label) { halign = Gtk.Align.CENTER };
        button.add_css_class("suggested-action");
        button.add_css_class("pill");
        return button;
    }

    internal Gtk.Label text_label(string text) {
        return new Gtk.Label(text) {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, max_width_chars = 52
        };
    }
}

}
