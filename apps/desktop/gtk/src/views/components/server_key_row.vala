namespace HolderLinux {

// This computer's public key, to be given to a Git server. Makes one when there is none.
public class ServerKeyRow : Adw.ActionRow {
    private ServerAccess access;
    private IUriLauncher launcher;
    private ITextClipboard clipboard;
    private bool on_gitlab;
    internal Gtk.Button button { get; private set; }

    // What came of pressing its button.
    public signal void said(string note);

    public ServerKeyRow(ServerAccess access, IUriLauncher launcher, ITextClipboard clipboard, bool on_gitlab) {
        Object(title: "This computer's public key", use_markup: false, subtitle_lines: 1);
        this.access = access;
        this.launcher = launcher;
        this.clipboard = clipboard;
        this.on_gitlab = on_gitlab;
        button = new Gtk.Button() { valign = Gtk.Align.CENTER };
        button.clicked.connect(use_key);
        add_suffix(button);
        access.read_key();
        render();
    }

    public void render() {
        var has_key = access.public_key != "";
        subtitle = has_key ? access.public_key : "It doesn't have one yet";
        button.label = !has_key ? "Make a Key" : on_gitlab ? "Copy and Open GitLab" : "Copy";
        button.sensitive = has_key || access.can_make_key;
    }

    private void use_key() {
        if (access.public_key == "") {
            make_key.begin();
            return;
        }
        clipboard.set_text(access.public_key);
        if (!on_gitlab) {
            said("Copied the key.");
            return;
        }
        try {
            launcher.launch(ServerPlace.GITLAB_KEYS_PAGE);
            said("Copied the key. Paste it on GitLab's page and clear the expiration date, or syncing stops on that " +
                 "day. Choose Add key, then come back here.");
        } catch (Error e) {
            said("Copied the key. Couldn't open the browser. Go to %s.".printf(ServerPlace.GITLAB_KEYS_PAGE));
        }
    }

    private async void make_key() {
        button.sensitive = false;
        var note = yield access.make_key();
        render();
        said(note);
    }
}

}
