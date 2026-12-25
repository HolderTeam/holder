namespace HolderLinux {

// For someone a project was shared with: when GitHub refuses this device, asks the repository's
// owner to add it, and says how that stands. Shown under the project's sync status.
public class DeviceAccessSection : Object {
    private IHolderApi? api;
    private IGitHubSharingApi? github;
    private IUriLauncher launcher;
    private ITextClipboard clipboard;
    private Project? project;
    private GitHubDeviceAccess? access;
    private GitHubProjectSharing? sharing;
    private string trouble = "";
    private bool refused = false;
    // The owner's answer was followed by one sync, so that a wrong one isn't tried for ever.
    private bool tried = false;
    private bool working = false;
    private uint generation = 0;

    internal GitHubAccountBox account_box;
    private Gtk.Label heading;
    private Gtk.Label state_label;
    private Gtk.Label key_label;
    private Gtk.Button ask_btn;
    private Gtk.Button invitation_btn;
    private Gtk.Button check_btn;
    private Gtk.Button copy_btn;

    public Gtk.Widget widget { get; private set; }

    public signal void toast_requested(string message);
    // The owner added this device, so the project can sync.
    public signal void sync_requested();

    public DeviceAccessSection(IUriLauncher? launcher = null, ITextClipboard? clipboard = null,
                               GitHubAccountBox? account_box = null) {
        this.launcher = launcher ?? new AppInfoUriLauncher();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        this.account_box = account_box ?? new GitHubAccountBox(this.launcher);
        this.account_box.account_changed.connect(() => { check.begin(); });
        widget = build_ui();
        render();
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        github = api as IGitHubSharingApi;
        account_box.set_api_client(github);
        forget();
    }

    // Follows the project shown, which is read again as it syncs.
    public void set_project(Project? shown) {
        var same = project != null && shown != null &&
            ((!) project).project_id == ((!) shown).project_id &&
            ((!) project).git_remote_url == ((!) shown).git_remote_url;
        project = shown;
        if (!same) {
            forget();
        } else if (!needs_attention()) {
            refused = false;
            tried = false;
            render();
        }
    }

    // Asks nothing unless the project is on GitHub and its last sync failed.
    public async void check() {
        if (working || github == null || api == null || !needs_attention()) {
            return;
        }
        var target = (!) project;
        var current = generation;
        working = true;
        render();
        var found_trouble = "";
        GitHubDeviceAccess? found = null;
        GitHubProjectSharing? shared = null;
        var is_refused = refused;
        var reached = false;
        yield account_box.refresh();
        if (current != generation) return;
        try {
            // Whether GitHub lets this device in comes first: a sync fails for other reasons too.
            var tested = yield ((!) api).test_project_git_remote(target.project_id);
            if (current != generation) return;
            reached = tested.status == "reachable";
            is_refused = tested.status == "auth_failed" || tested.status == "not_found" ||
                (reached && target.sync.last_push_status == "auth_failed");
            if (is_refused || (reached && refused)) {
                found = yield ((!) github).get_github_device_access(target.project_id);
                if (current != generation) return;
                if (found.status == "not_asked" || found.status == "accepted") {
                    shared = yield ((!) github).get_github_sharing(target.project_id);
                    if (current != generation) return;
                }
            }
        } catch (Error e) {
            if (current != generation) return;
            found_trouble = e.message;
        }
        working = false;
        trouble = found_trouble;
        if (found_trouble == "") {
            access = found;
            sharing = shared;
            var added = found != null &&
                (((!) found).status == "added" || ((!) found).status == "accepted");
            if (added && reached && !tried) {
                tried = true;
                is_refused = false;
                toast_requested("%s added this device.".printf(owner()));
                sync_requested();
            }
        }
        refused = is_refused;
        render();
    }

    internal async void ask() {
        if (working || github == null || project == null) {
            return;
        }
        var target = (!) project;
        var current = generation;
        working = true;
        render();
        try {
            var asked = yield ((!) github).request_github_device_access(target.project_id);
            if (current != generation) return;
            access = asked;
            tried = false;
            trouble = "";
        } catch (Error e) {
            if (current != generation) return;
            trouble = "Couldn't ask: %s".printf(e.message);
        }
        working = false;
        render();
    }

    private async void copy_request() {
        if (working || github == null || project == null) {
            return;
        }
        var current = generation;
        try {
            var text = yield ((!) github).get_github_device_access_text(((!) project).project_id);
            if (current != generation) return;
            toast_requested(clipboard.set_text(text)
                ? "Copied the request. Send it to %s.".printf(owner()) : "Couldn't copy the request.");
        } catch (Error e) {
            if (current != generation) return;
            trouble = e.message;
            render();
        }
    }

    private void open_invitation() {
        try {
            launcher.launch("https://github.com/%s/invitations".printf(repository()));
        } catch (Error e) {
            toast_requested("Couldn't open GitHub.");
        }
    }

    private void forget() {
        generation++;
        access = null;
        sharing = null;
        trouble = "";
        refused = false;
        tried = false;
        working = false;
        render();
    }

    private bool needs_attention() {
        if (project == null || repository() == "") {
            return false;
        }
        var sync = ((!) project).sync;
        return sync.last_sync_error.strip() != "" || sync.last_push_status == "auth_failed";
    }

    // owner/repo, or empty for another host.
    private string repository() {
        var url = GitSyncPresenter.web_url_from_remote(
            project != null ? (((!) project).git_remote_url ?? "").strip() : "");
        var start = "https://github.com/";
        return url.down().has_prefix(start) ? url.substring(start.length) : "";
    }

    private string owner() {
        return repository().split("/")[0];
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        root.set_name("git-device-access");
        heading = new Gtk.Label("") { xalign = 0.0f };
        heading.add_css_class("heading");
        root.append(heading);
        root.append(account_box.widget);
        state_label = new Gtk.Label("") { xalign = 0.0f, wrap = true };
        root.append(state_label);
        key_label = new Gtk.Label("") {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
        key_label.add_css_class("dim-label");
        root.append(key_label);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        ask_btn = new Gtk.Button();
        ask_btn.add_css_class("suggested-action");
        ask_btn.clicked.connect(() => { ask.begin(); });
        actions.append(ask_btn);
        invitation_btn = new Gtk.Button.with_label("Open the invitation on GitHub");
        invitation_btn.clicked.connect(() => { open_invitation(); });
        actions.append(invitation_btn);
        check_btn = new Gtk.Button.with_label("Check again");
        check_btn.clicked.connect(() => { check.begin(); });
        actions.append(check_btn);
        copy_btn = new Gtk.Button.with_label("Copy request to send");
        copy_btn.set_tooltip_text("For an owner who can't be asked through GitHub");
        copy_btn.clicked.connect(() => { copy_request.begin(); });
        actions.append(copy_btn);
        root.append(actions);
        return root;
    }

    private void render() {
        widget.set_visible(needs_attention() && (refused || trouble != ""));
        var status = access != null ? ((!) access).status : "";
        var permission = sharing != null ? ((!) sharing).access : "";
        state_label.set_text(trouble != "" ? trouble
            : GitHubSharingText.device_access(repository(), access, permission));
        var fingerprint = access != null ? ((!) access).key_fingerprint : "";
        key_label.set_text("This device's key: %s".printf(fingerprint));
        key_label.set_visible(fingerprint != "" && status == "waiting");

        var again = status == "added" || status == "declined";
        var can_ask = permission == "write" || permission == "admin";
        heading.set_text(status == "accepted" ? "This device can't sync any more" : "This device can't sync yet");
        ask_btn.set_label(again ? "Ask again"
            : (status == "accepted" ? "Ask %s to add it again" : "Ask %s to add this device").printf(owner()));
        ask_btn.set_visible(again || ((status == "not_asked" || status == "accepted") && can_ask));
        ask_btn.set_sensitive(!working);
        invitation_btn.set_visible(status == "not_asked" && permission == "not_visible");
        check_btn.set_sensitive(!working);
        copy_btn.set_sensitive(!working);
    }
}

}
