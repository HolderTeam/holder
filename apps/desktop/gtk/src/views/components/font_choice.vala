namespace HolderLinux {

// A switch for a font of your own, and below it the font, which opens the chooser.
internal class FontChoice : Object {
    public Adw.SwitchRow switch_row { get; private set; }
    public Adw.ActionRow font_row { get; private set; }
    private IFontPicker picker;

    public signal void switched(bool custom);
    public signal void picked(Pango.FontDescription font);

    public FontChoice(string title, bool custom, string font, IFontPicker picker) {
        this.picker = picker;
        switch_row = new Adw.SwitchRow() { title = title, active = custom };
        font_row = new Adw.ActionRow() { title = font, activatable = true };
        font_row.add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic") {
            accessible_role = Gtk.AccessibleRole.PRESENTATION
        });
        switch_row.bind_property("active", font_row, "visible", BindingFlags.SYNC_CREATE);
        switch_row.notify["active"].connect(on_switched);
        font_row.activated.connect(on_activated);
    }

    public void add_to(Adw.PreferencesGroup group) {
        group.add(switch_row);
        group.add(font_row);
    }

    private void on_switched() {
        switched(switch_row.active);
    }

    private void on_activated() {
        pick.begin();
    }

    private async void pick() {
        try {
            var font = yield picker.pick_font(font_row.get_root() as Gtk.Window,
                                              Pango.FontDescription.from_string(font_row.title));
            if (font != null) picked((!) font);
        } catch (IOError.CANCELLED e) {
            // Closing the chooser leaves the current font unchanged.
        } catch (Error e) {
            warning("Unable to choose a font: %s", e.message);
        }
    }
}

}
