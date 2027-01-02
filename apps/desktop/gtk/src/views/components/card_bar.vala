namespace HolderLinux {

// Above the open card's text: buttons for its formatting, and the card's own menu.
internal class CardBar : Gtk.Box {
    // The same commands as the keys in MarkdownKeyMap, which the tooltips name. All of them are here; those that
    // Android has too are in its order.
    internal class FormatButton : Gtk.Button {
        public uint keyval { get; private set; }
        public Gdk.ModifierType modifiers { get; private set; }

        public FormatButton(string name, Gtk.Widget face, uint keyval, bool shift = false) {
            this.keyval = keyval;
            modifiers = MainKey.mask();
            if (shift) modifiers |= Gdk.ModifierType.SHIFT_MASK;
            child = face;
            // The text keeps its cursor and what is selected.
            focus_on_click = false;
            tooltip_text = "%s (%s)".printf(name, Gtk.accelerator_get_label(keyval, modifiers));
            add_css_class("flat");
            // As narrow as a button with an icon, so that all are evenly spaced.
            add_css_class("image-button");
            update_property(Gtk.AccessibleProperty.LABEL, name, -1);
        }
    }

    private Gtk.FlowBox formatting = new Gtk.FlowBox() {
        selection_mode = Gtk.SelectionMode.NONE, min_children_per_line = 3, max_children_per_line = 14,
        hexpand = true, halign = Gtk.Align.START, valign = Gtk.Align.CENTER
    };
    internal Gee.ArrayList<FormatButton> buttons = new Gee.ArrayList<FormatButton>();
    public Gtk.MenuButton menu_btn { get; private set; }

    public signal void format_requested(uint keyval, Gdk.ModifierType modifiers);

    public CardBar(GLib.MenuModel card_menu) {
        Object(orientation: Gtk.Orientation.HORIZONTAL, spacing: 6, margin_start: 6, margin_end: 6);
        add_button("Bold", text_face("<b>B</b>"), Gdk.Key.b);
        add_button("Italic", text_face("<i>I</i>"), Gdk.Key.i);
        add_button("Strikethrough", icon("holder-strikethrough-symbolic"), Gdk.Key.x, true);
        add_button("Heading", text_face("H"), Gdk.Key.slash);
        add_button("Link to a card", text_face("[[ ]]"), Gdk.Key.l);
        add_button("Web link…", icon("holder-web-link-symbolic"), Gdk.Key.k);
        add_button("Bullet list", icon("holder-list-bullet-symbolic"), Gdk.Key.@8, true);
        add_button("Numbered list", icon("holder-list-numbered-symbolic"), Gdk.Key.@7, true);
        add_button("To-do list", icon("holder-list-todo-symbolic"), Gdk.Key.@9, true);
        add_button("Decrease indent", icon("format-indent-less-symbolic"), Gdk.Key.bracketleft);
        add_button("Increase indent", icon("format-indent-more-symbolic"), Gdk.Key.bracketright);
        add_button("Quote", icon("holder-quote-symbolic"), Gdk.Key.period, true);
        add_button("Code", text_face("<tt>&lt;/&gt;</tt>"), Gdk.Key.c, true);
        add_button("Clear formatting", icon("holder-clear-formatting-symbolic"), Gdk.Key.backslash);
        append(formatting);
        menu_btn = new Gtk.MenuButton() {
            icon_name = "view-more-symbolic", tooltip_text = "More for this card", menu_model = card_menu,
            halign = Gtk.Align.END, hexpand = true, valign = Gtk.Align.START
        };
        menu_btn.add_css_class("flat");
        append(menu_btn);
    }

    public bool formatting_hidden {
        get { return !formatting.visible; }
        set { formatting.visible = !value; }
    }

    public bool can_format {
        get { return formatting.sensitive; }
        set { formatting.sensitive = value; }
    }

    private static Gtk.Widget text_face(string markup) {
        return new Gtk.Label(markup) { use_markup = true };
    }

    private static Gtk.Widget icon(string name) {
        return new Gtk.Image.from_icon_name(name);
    }

    private void add_button(string name, Gtk.Widget face, uint keyval, bool shift = false) {
        var button = new FormatButton(name, face, keyval, shift);
        button.clicked.connect(on_button_clicked);
        buttons.add(button);
        // The button takes the focus, not the box's cell around it.
        formatting.append(new Gtk.FlowBoxChild() { child = button, focusable = false });
    }

    private void on_button_clicked(Gtk.Button sender) {
        var button = (FormatButton) sender;
        format_requested(button.keyval, button.modifiers);
    }
}

}
