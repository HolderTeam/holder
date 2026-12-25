namespace HolderLinux {

// Says why GitHub refuses a project, and offers the sign-in that puts it right. Shown under the
// project's sync status, only while GitHub refuses it.
public class GitHubAccessSection : Object {
    private IHolderApi? api;
    private IGitHubSharingApi? github;
    private IUriLauncher launcher;
    private Project? project;
    private string permission = "";
    private string trouble = "";
    private bool refused = false;
    private bool working = false;
    private uint generation = 0;

    internal GitHubAccountBox account_box;
    private Gtk.Label state_label;
    private Gtk.Button invitation_btn;
    private Gtk.Button check_btn;

    public Gtk.Widget widget { get; private set; }

    // GitHub lets this device in now, so the project can sync.
    public signal void sync_requested();
    public signal void toast_requested(string message);

    public GitHubAccessSection(IUriLauncher? launcher = null, GitHubAccountBox? account_box = null) {
        this.launcher = launcher ?? new AppInfoUriLauncher();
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
        var found_permission = "";
        var is_refused = refused;
        var let_in = false;
        yield account_box.refresh();
        if (current != generation) return;
        try {
            // Whether GitHub lets this device in comes first: a sync fails for other reasons too.
            var tested = yield ((!) api).test_project_git_remote(target.project_id);
            if (current != generation) return;
            var reached = tested.status == "reachable";
            is_refused = tested.status == "auth_failed" || tested.status == "not_found" ||
                (reached && target.sync.last_push_status == "auth_failed");
            if (is_refused) {
                found_permission = (yield ((!) github).get_github_sharing(target.project_id)).access;
                if (current != generation) return;
                // The push was refused before this account was signed in, or invited.
                let_in = reached && GitHubSharingText.can_push(found_permission) && permission != "" &&
                    !GitHubSharingText.can_push(permission);
            } else {
                let_in = reached && refused;
            }
        } catch (Error e) {
            if (current != generation) return;
            found_trouble = e.message;
        }
        working = false;
        trouble = found_trouble;
        if (found_trouble == "") {
            permission = found_permission != "" ? found_permission : "signed_out";
            refused = is_refused && !let_in;
        }
        render();
        if (let_in) {
            sync_requested();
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
        permission = "";
        trouble = "";
        refused = false;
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

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        root.set_name("git-github-access");
        var heading = new Gtk.Label("GitHub won't let this project sync") { xalign = 0.0f };
        heading.add_css_class("heading");
        root.append(heading);
        root.append(account_box.widget);
        state_label = new Gtk.Label("") { xalign = 0.0f, wrap = true };
        root.append(state_label);
        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        invitation_btn = new Gtk.Button.with_label("Look for the invitation on GitHub");
        invitation_btn.clicked.connect(() => { open_invitation(); });
        actions.append(invitation_btn);
        check_btn = new Gtk.Button.with_label("Check again");
        check_btn.clicked.connect(() => { check.begin(); });
        actions.append(check_btn);
        root.append(actions);
        return root;
    }

    private void render() {
        widget.set_visible(needs_attention() && (refused || trouble != ""));
        state_label.set_text(trouble != "" ? trouble : GitHubSharingText.refused(repository(), permission));
        invitation_btn.set_visible(trouble == "" && permission == "not_visible");
        check_btn.set_sensitive(!working);
    }
}

}
