namespace HolderLinux {

// In the place of a card, for a project whose cards can't be read on this device.
internal class LockedPage : Object {
    public Gtk.Widget widget { get; private set; }
    public signal void unlock_requested();
    public signal void open_file_requested();
    public signal void no_file_requested();

    private Gtk.Label title = new Gtk.Label("") { wrap = true, justify = Gtk.Justification.CENTER };
    private Gtk.Label text = new Gtk.Label("") {
        wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, justify = Gtk.Justification.CENTER, max_width_chars = 56
    };
    private Gtk.Label outcome = new Gtk.Label("") { wrap = true, visible = false };
    private Gtk.Button unlock_btn = new Gtk.Button.with_mnemonic("_Unlock…");
    private Gtk.Button file_btn = new Gtk.Button.with_mnemonic("_Open Recovery File…");
    private Gtk.Button no_file_btn = new Gtk.Button.with_mnemonic("I Have _No Recovery File");

    public LockedPage() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            valign = Gtk.Align.CENTER, margin_top = 24, margin_bottom = 24, margin_start = 24, margin_end = 24
        };
        var icon = new Gtk.Image.from_icon_name("changes-prevent-symbolic") { pixel_size = 64 };
        icon.add_css_class("dim-label");
        title.add_css_class("title-1");
        box.append(icon);
        box.append(title);
        box.append(text);
        var buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 10) { halign = Gtk.Align.CENTER };
        foreach (var button in new Gtk.Button[] {unlock_btn, file_btn, no_file_btn}) {
            button.add_css_class("pill");
            buttons.append(button);
        }
        box.append(buttons);
        box.append(outcome);
        widget = new Gtk.ScrolledWindow() {
            child = new Adw.Clamp() { child = box, maximum_size = 560 }, hscrollbar_policy = Gtk.PolicyType.NEVER
        };
        unlock_btn.clicked.connect(() => { unlock_requested(); });
        file_btn.clicked.connect(() => { open_file_requested(); });
        no_file_btn.clicked.connect(() => { no_file_requested(); });
    }

    public void show_lock(string project, ProjectLock why) {
        var gone = why == ProjectLock.KEY_GONE;
        title.label = "%s Is Locked".printf(project);
        text.label = gone
            ? "Your cards are still on this computer, but Holder can't find the key that opens them. This can happen " +
              "after a forgotten computer password was reset. Changing your password the normal way doesn't cause it." +
              "\n\nYour recovery file has the key."
            : "Your cards are still on this computer. The key that opens them is in your computer's password store, " +
              "and Holder can't get it from there.\n\nChoose Unlock. If your computer asks for a password, and yours " +
              "was reset, try the old one.";
        unlock_btn.visible = !gone;
        no_file_btn.visible = gone;
        set_suggested(unlock_btn, !gone);
        set_suggested(file_btn, gone);
        outcome.visible = false;
    }

    public void set_busy(bool busy) {
        unlock_btn.sensitive = !busy;
        if (busy) outcome.visible = false;
    }

    public void say(string what) {
        outcome.label = what;
        outcome.visible = true;
    }

    private static void set_suggested(Gtk.Button button, bool suggested) {
        if (suggested) button.add_css_class("suggested-action");
        else button.remove_css_class("suggested-action");
    }
}

}
