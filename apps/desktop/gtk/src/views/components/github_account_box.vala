namespace HolderLinux {

// This device's GitHub sign-in: who is signed in, and signing in with a code typed on github.com.
// Both sharing tools show one; the daemon holds the sign-in.
public class GitHubAccountBox : Object {
    public const uint POLL_MS = 2000;

    private Gtk.Label state_label;
    private Gtk.Label code_label;
    private Gtk.Button sign_in_btn;
    private Gtk.Button open_btn;
    private Gtk.Button cancel_btn;
    private Gtk.Button sign_out_btn;
    private IGitHubSharingApi? api;
    private IUriLauncher launcher;
    private uint poll_ms;
    private GitHubAccountState account = new GitHubAccountState();
    private GitHubSignInState? attempt;
    internal string trouble { get; private set; default = ""; }
    private bool busy = false;
    private uint generation = 0;

    public Gtk.Widget widget { get; private set; }

    public bool signed_in { get { return account.signed_in; } }
    public string login { get { return account.login; } }
    public bool has_trouble { get { return trouble != ""; } }
    // What to type on GitHub; empty when nobody is signing in.
    internal string user_code { get { return attempt != null ? ((!) attempt).user_code : ""; } }

    // Somebody signed in or out here.
    public signal void account_changed();
    // Anything this shows is different, for a view that shows it another way.
    internal signal void changed();

    public GitHubAccountBox(IUriLauncher? launcher = null, uint poll_ms = POLL_MS) {
        this.launcher = launcher ?? new AppInfoUriLauncher();
        this.poll_ms = poll_ms;

        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        state_label = new Gtk.Label("") { xalign = 0.0f, wrap = true };
        root.append(state_label);
        code_label = new Gtk.Label("") { xalign = 0.0f, selectable = true };
        code_label.add_css_class("title-2");
        root.append(code_label);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        sign_in_btn = new Gtk.Button.with_label("Sign in to GitHub");
        sign_in_btn.clicked.connect(() => { sign_in.begin(); });
        open_btn = new Gtk.Button.with_label("Open GitHub");
        open_btn.add_css_class("suggested-action");
        open_btn.clicked.connect(() => { open_verification_page(); });
        cancel_btn = new Gtk.Button.with_label("Cancel sign-in");
        cancel_btn.clicked.connect(() => { cancel.begin(); });
        sign_out_btn = new Gtk.Button.with_label("Sign out");
        sign_out_btn.clicked.connect(() => { sign_out.begin(); });
        actions.append(sign_in_btn);
        actions.append(open_btn);
        actions.append(cancel_btn);
        actions.append(sign_out_btn);
        root.append(actions);
        widget = root;
        render();
    }

    // Whether this sign-in is still the one shown: not cancelled, nor replaced by a newer one.
    private bool is_current(string attempt_id) {
        return attempt != null && ((!) attempt).attempt_id == attempt_id;
    }

    public void set_api_client(IGitHubSharingApi? api) {
        this.api = api;
        generation++;
        attempt = null;
        busy = false;
        trouble = "";
        account = new GitHubAccountState();
        render();
    }

    public async void refresh() {
        if (api == null || attempt != null) {
            return;
        }
        var current = generation;
        try {
            var read = yield ((!) api).get_github_account();
            if (current != generation) return;
            account = read;
            trouble = "";
        } catch (Error e) {
            if (current != generation) return;
            trouble = e.message;
        }
        render();
    }

    internal async void sign_in() {
        if (api == null || busy || attempt != null) {
            return;
        }
        var current = generation;
        var client = (!) api;
        busy = true;
        trouble = "";
        render();
        var attempt_id = "";
        try {
            var latest = yield client.start_github_sign_in();
            if (current != generation) return;
            busy = false;
            attempt = latest;
            attempt_id = latest.attempt_id;
            render();
            while (latest.status == "pending") {
                yield wait();
                // Cancelled here, or another backend.
                if (current != generation || !is_current(attempt_id)) return;
                try {
                    latest = yield client.get_github_sign_in(latest.attempt_id);
                } catch (ApiError.TRANSPORT e) {
                    continue; // the code is still good
                }
                if (current != generation || !is_current(attempt_id)) return;
            }
            attempt = null;
            if (latest.status != "connected") {
                trouble = latest.message != "" ? latest.message : "GitHub sign-in didn't finish.";
                render();
                return;
            }
        } catch (Error e) {
            if (current != generation || (attempt_id != "" && !is_current(attempt_id))) return;
            busy = false;
            attempt = null;
            trouble = e.message;
            render();
            return;
        }
        yield refresh();
        account_changed();
    }

    internal async void cancel() {
        var stopped = attempt;
        if (stopped == null || api == null) {
            return;
        }
        attempt = null;
        render();
        try {
            var ended = yield ((!) api).cancel_github_sign_in(((!) stopped).attempt_id);
            if (ended.status != "connected") {
                return;
            }
        } catch (Error e) {
            return; // it runs out by itself
        }
        // They had just entered the code.
        yield refresh();
        account_changed();
    }

    internal async void sign_out() {
        if (api == null || busy) {
            return;
        }
        var current = generation;
        busy = true;
        render();
        try {
            yield ((!) api).sign_out_of_github();
            if (current != generation) return;
            account = new GitHubAccountState();
            trouble = "";
        } catch (Error e) {
            if (current != generation) return;
            trouble = e.message;
        }
        busy = false;
        render();
        account_changed();
    }

    internal void open_verification_page() {
        // Only ever GitHub's own page, whatever the answer said.
        if (attempt == null || !((!) attempt).verification_url.has_prefix("https://github.com/")) {
            return;
        }
        try {
            launcher.launch(((!) attempt).verification_url);
        } catch (Error e) {
            trouble = "Couldn't open the browser. Go to %s.".printf(((!) attempt).verification_url);
            render();
        }
    }

    private async void wait() {
        Timeout.add(poll_ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }

    private void render() {
        var waiting = attempt != null;
        string text;
        if (waiting) {
            text = "Enter this code at %s, on this or any other device.".printf(((!) attempt).verification_url);
        } else if (account.signed_in) {
            text = "Signed in to GitHub as %s.".printf(account.login);
        } else if (account.needs_sign_in) {
            text = "GitHub no longer accepts this sign-in. Sign in again.";
        } else {
            text = "Not signed in to GitHub.";
        }
        state_label.set_text(trouble != "" ? text + "\n" + trouble : text);
        code_label.set_visible(waiting);
        code_label.set_text(waiting ? ((!) attempt).user_code : "");
        open_btn.set_visible(waiting);
        cancel_btn.set_visible(waiting);
        sign_in_btn.set_visible(!waiting && !account.signed_in);
        sign_in_btn.set_sensitive(api != null && !busy);
        sign_out_btn.set_visible(!waiting && account.signed_in);
        sign_out_btn.set_sensitive(!busy);
        changed();
    }
}

}
