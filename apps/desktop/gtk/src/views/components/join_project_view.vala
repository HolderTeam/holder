namespace HolderLinux {

// Opening a project somebody shared over GitHub: from the file they sent to having its cards.
// The person only signs in; accepting the invitation and fetching the cards follow by themselves.
public class JoinProjectView : Object {
    // GitHub can take a moment to let in someone who has just joined.
    public const uint RETRY_MS = 1500;
    private const int TRIES = 6;

    private IHolderApi api;
    private IGitHubSharingApi github;
    private Project project;
    private string file;
    private GitHubAccountBox account_box;
    private IUriLauncher launcher;
    private uint retry_ms;
    private bool working = false;
    private bool closed = false;

    private Gtk.Label message_label;
    private Gtk.Label details_label;
    private Gtk.Spinner spinner;
    private Gtk.Button again_btn;
    private Gtk.Button github_btn;

    public Gtk.Widget widget { get; private set; }

    // The cards are here. The text is empty unless there's something to know about the project.
    public signal void finished(string note);

    public JoinProjectView(IHolderApi api, IGitHubSharingApi github, Project project, string file,
                           IUriLauncher? launcher = null, GitHubAccountBox? account_box = null,
                           uint retry_ms = RETRY_MS) {
        this.api = api;
        this.github = github;
        this.project = project;
        this.file = file;
        this.launcher = launcher ?? new AppInfoUriLauncher();
        this.account_box = account_box ?? new GitHubAccountBox(this.launcher);
        this.retry_ms = retry_ms;

        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 12) {
            margin_top = 12, margin_bottom = 18, margin_start = 18, margin_end = 18
        };
        var status = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 12);
        spinner = new Gtk.Spinner();
        status.append(spinner);
        message_label = new Gtk.Label("") { xalign = 0.0f, wrap = true, hexpand = true };
        status.append(message_label);
        root.append(status);
        details_label = new Gtk.Label("") { xalign = 0.0f, wrap = true, selectable = true };
        details_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        details_label.add_css_class("dim-label");
        details_label.add_css_class("caption");
        root.append(details_label);
        root.append(this.account_box.widget);
        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        again_btn = new Gtk.Button.with_label("Try again");
        again_btn.add_css_class("suggested-action");
        again_btn.clicked.connect(() => { start.begin(); });
        actions.append(again_btn);
        github_btn = new Gtk.Button.with_label("Look for the invitation on GitHub");
        github_btn.clicked.connect(open_invitation);
        actions.append(github_btn);
        root.append(actions);
        widget = root;

        this.account_box.set_api_client(github);
        this.account_box.account_changed.connect(() => { start.begin(); });
        say_working("One moment…");
    }

    public async void start() {
        if (working || closed) {
            return;
        }
        working = true;
        say_working("One moment…");
        yield account_box.refresh();
        if (closed) return;
        if (!account_box.signed_in) {
            say("“%s” is shared through GitHub. Sign in, and Holder does the rest.".printf(project.name));
            again_btn.set_visible(account_box.has_trouble);
            return;
        }
        string outcome;
        try {
            outcome = yield github.join_github_project(project.project_id, file);
        } catch (Error e) {
            if (closed) return;
            say("Couldn't open “%s” yet.".printf(project.name), e.message);
            again_btn.set_visible(true);
            return;
        }
        if (closed) return;
        if (!GitHubSharingText.has_joined(outcome)) {
            say(GitHubSharingText.not_joined(account_box.login, outcome));
            again_btn.set_visible(true);
            github_btn.set_visible(outcome == "not_invited");
            return;
        }
        say_working("Getting the cards…");
        var problem = "";
        for (var tried = 0; tried < TRIES; tried++) {
            if (tried > 0) {
                yield wait();
                if (closed) return;
            }
            try {
                var synced = yield api.sync_project_git(project.project_id);
                if (closed) return;
                if (synced.pull.status == "succeeded") {
                    working = false;
                    finished(outcome == "read_only"
                        ? "You can read “%s”, but not change it.".printf(project.name) : "");
                    return;
                }
                problem = synced.pull.error_message;
            } catch (Error e) {
                if (closed) return;
                problem = e.message;
            }
        }
        say("You're in, but the cards haven't arrived yet.", problem);
        again_btn.set_visible(true);
    }

    // Nobody is looking any more.
    public void close() {
        closed = true;
        account_box.set_api_client(null);
    }

    private void open_invitation() {
        // GitHub shows whoever is signed in there their invitation, or that there is none.
        try {
            launcher.launch(GitSyncPresenter.web_url_from_remote(project.git_remote_url ?? "") + "/invitations");
        } catch (Error e) {
            details_label.set_text("Couldn't open the browser: %s".printf(e.message));
            details_label.set_visible(true);
        }
    }

    private async void wait() {
        Timeout.add(retry_ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }

    private void say_working(string text) {
        show_state(text, "", true);
    }

    private void say(string text, string details = "") {
        working = false;
        show_state(text, details, false);
    }

    private void show_state(string text, string details, bool busy) {
        message_label.set_text(text);
        details_label.set_text(details);
        details_label.set_visible(details != "");
        spinner.set_visible(busy);
        spinner.set_spinning(busy);
        account_box.widget.set_visible(!busy);
        again_btn.set_visible(false);
        github_btn.set_visible(false);
    }
}

}
