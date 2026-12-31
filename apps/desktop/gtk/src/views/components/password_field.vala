namespace HolderLinux {

// A password for a new file: Holder makes one up, which can be copied, swapped or replaced by the
// person's own. It is shown, as it has to be written down.
public class PasswordField : Gtk.Box {
    private IPasswordMaker maker;
    private ITextClipboard clipboard;
    private Gtk.Label advice = DialogParts.text_label("");
    private Gtk.Label copied = DialogParts.text_label("");
    private bool filling = false;
    private uint asked = 0;
    internal Gtk.TextView entry { get; private set; }
    internal Gtk.Button copy_btn { get; private set; }
    internal Gtk.Button make_btn { get; private set; }

    // Whether the person typed it, so that they may remember it.
    public bool own { get; private set; default = false; }
    public string text {
        owned get { return entry.buffer.text.replace("\n", " "); }
    }

    public signal void changed();
    public signal void activated();

    public PasswordField(IPasswordMaker maker, ITextClipboard clipboard) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 8);
        this.maker = maker;
        this.clipboard = clipboard;
        append(new Gtk.Label("Password for the file") { xalign = 0.0f });
        entry = new Gtk.TextView() {
            wrap_mode = Gtk.WrapMode.WORD_CHAR, accepts_tab = false,
            input_hints = Gtk.InputHints.NO_SPELLCHECK | Gtk.InputHints.NO_EMOJI | Gtk.InputHints.PRIVATE,
            top_margin = 12, bottom_margin = 12, left_margin = 12, right_margin = 12
        };
        entry.add_css_class("card");
        entry.add_css_class("title-4");
        entry.update_property(Gtk.AccessibleProperty.LABEL, "Password for the file", -1);
        entry.buffer.changed.connect(edited);
        var keys = new Gtk.EventControllerKey();
        keys.key_pressed.connect(key_pressed);
        entry.add_controller(keys);
        append(entry);
        copy_btn = new Gtk.Button.with_label("Copy");
        copy_btn.clicked.connect(copy);
        make_btn = new Gtk.Button.with_label("Different Words");
        make_btn.clicked.connect(() => { make.begin(); });
        var buttons = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8) { halign = Gtk.Align.CENTER };
        buttons.append(copy_btn);
        buttons.append(make_btn);
        append(buttons);
        foreach (var label in new Gtk.Label[] { copied, advice }) {
            label.add_css_class("dim-label");
            append(label);
        }
        copied.visible = false;
        render();
    }

    public void fill(string password, bool own) {
        filling = true;
        entry.buffer.text = password;
        filling = false;
        this.own = own;
        render();
    }

    public async void make() {
        var mine = ++asked;
        try {
            var made = yield maker.make_password();
            // Whatever was typed meanwhile stays.
            if (mine == asked) fill(made, false);
        } catch (Error e) {
            if (mine != asked) return;
            // Any words that are there already are still Holder's.
            if (text.strip() == "") own = true;
            render();
            copied.label = (own ? "Holder couldn't make a password up, so choose one yourself. (%s)"
                                : "Holder couldn't make other words up. (%s)").printf(e.message);
            copied.visible = true;
        }
    }

    // Stays with this password, even if other words are on their way.
    public void keep() {
        asked++;
    }

    private void edited() {
        if (filling) return;
        asked++;
        own = true;
        render();
    }

    private void render() {
        make_btn.label = own ? "Make One for Me" : "Different Words";
        copy_btn.sensitive = text.strip() != "";
        advice.label = RecoveryDialogPin.advice(text, own);
        copied.visible = false;
        changed();
    }

    private void copy() {
        copied.label = PasswordClipboard.copy(clipboard, text);
        copied.visible = true;
    }

    private bool key_pressed(uint keyval, uint keycode, Gdk.ModifierType state) {
        if (keyval != Gdk.Key.Return && keyval != Gdk.Key.KP_Enter) return false;
        activated();
        return true;
    }
}

}
