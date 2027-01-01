namespace HolderLinux {

public enum InviteStage {
    ASK,     // for a name, a password, or both
    WORKING,
    ALLOW,   // something has to be put right on GitHub first
    SEND     // the file is ready
}

// Inviting someone to a project over GitHub, then making the file they need to open it. A project
// that is only on this device gets a private repository first. This carries on when nobody watches.
// With no invitation to make, it is only the file: for someone invited before, or on another host.
public class ProjectInvite : Object, IPasswordMaker {
    public const uint SETUP_POLL_MS = 3000;
    private const int SETUP_POLLS = 200;

    private IHolderApi api;
    private IGitHubSharingApi? github;
    private uint retry_ms;
    private uint setup_poll_ms;
    private string typed = "";
    private int64 invitation = 0;
    private string outcome = "";
    private string repository;
    private GitHubSetupResult? setup;
    private bool waiting = false;

    public Project project { get; private set; }
    // Whether somebody is invited, and not only sent the file.
    public bool invites { get; private set; }
    public string login { get; private set; default = ""; }
    public InviteStage stage { get; private set; default = InviteStage.ASK; }
    // What went wrong, or what to do on GitHub.
    public string note { get; private set; default = ""; }
    public Gee.ArrayList<string> steps { get; private set; default = new Gee.ArrayList<string>(); }
    public int step { get; private set; default = 0; }
    public string file { get; private set; default = ""; }
    // Kept for as long as this is, to show beside the file.
    public string password { get; set; default = ""; }
    public bool own_password { get; set; default = false; }
    // Set by whoever shows this. How it ended is told to `ended` when nobody does.
    public bool watched { get; set; default = false; }
    public bool encrypted {
        get { return project.privacy_mode == "encrypted_git"; }
    }

    public signal void changed();
    // GitHub has a new invitation, or let somebody in.
    public signal void invited();
    public signal void ended(string message);

    public ProjectInvite(IHolderApi api, Project project, string repository = "",
                         uint retry_ms = SharedProjectSync.RETRY_MS, uint setup_poll_ms = SETUP_POLL_MS) {
        this.api = api;
        this.github = api as IGitHubSharingApi;
        this.project = project;
        this.repository = repository;
        this.invites = true;
        this.retry_ms = retry_ms;
        this.setup_poll_ms = setup_poll_ms;
    }

    // Only the file, for someone who was invited before; with no name, for whoever can open the
    // project's repository.
    public ProjectInvite.only_file(IHolderApi api, Project project, string login = "", int64 invitation = 0) {
        this(api, project);
        this.invites = false;
        this.login = login;
        this.invitation = invitation;
    }

    public async string make_password() throws Error {
        return yield api.generate_password();
    }

    // Fills in who, for someone whose invitation ran out.
    public void suggest(string login) {
        this.login = login;
    }

    public async void start(string typed, string typed_password) {
        if (stage == InviteStage.WORKING) return;
        this.typed = typed;
        password = typed_password;
        note = "";
        setup = null;
        if (invites) {
            var name = GitHubSharingText.login_name(typed);
            if (name == null) {
                stop_with("That isn't a GitHub username.");
                return;
            }
            // Someone already invited, whose file couldn't be made, needs only the file.
            if (outcome != "" && login.down() != ((!) name).down()) outcome = "";
            login = (!) name;
        }
        steps.clear();
        step = 0;
        var to_invite = invites && outcome == "";
        if (to_invite) {
            if (project.is_only_here) steps.add("Making a private place on GitHub");
            steps.add("Sending the cards");
            steps.add("Inviting %s".printf(login));
        }
        steps.add("Making the file");
        stage = InviteStage.WORKING;
        changed();
        if (to_invite) {
            if (!(yield put_on_github())) return;
            if (!(yield invite())) return;
        }
        yield make_file();
    }

    // Makes sure that the person will find the project's cards.
    private async bool put_on_github() {
        if (project.is_only_here) {
            try {
                var made = yield ((!) github).set_up_github_repository(project.project_id);
                if (made.outcome != "ready") {
                    setup = made;
                    note = GitHubSharingText.setup_needed(made);
                    stage = InviteStage.ALLOW;
                    changed();
                    if (!watched) ended("%s wasn't shared yet, as GitHub needs you to allow it.".printf(project.label));
                    return false;
                }
                foreach (var listed in yield api.list_projects()) {
                    if (listed.project_id == project.project_id) project.git_remote_url = listed.git_remote_url;
                }
                repository = made.repository;
            } catch (Error e) {
                stop_with("Couldn't set the project up on GitHub: %s".printf(e.message));
                return false;
            }
            next_step();
        }
        var problem = yield SharedProjectSync.run(api, project.project_id, true, retry_ms);
        if (problem != "") {
            stop_with("Couldn't send the project's cards to GitHub, so nobody has been invited yet. Try again. (%s)"
                .printf(problem));
            return false;
        }
        next_step();
        return true;
    }

    private async bool invite() {
        try {
            var result = yield ((!) github).invite_github_contributor(project.project_id, login);
            if (GitHubSharingText.invited(login, result.outcome) == "") {
                stop_with("GitHub has no account called %s.".printf(login));
                return false;
            }
            outcome = result.outcome;
            invitation = result.invitation_id;
        } catch (Error e) {
            stop_with("Couldn't invite %s: %s".printf(login, e.message));
            return false;
        }
        next_step();
        invited();
        return true;
    }

    private async void make_file() {
        try {
            var pin = encrypted ? password : "";
            if (invitation != 0 && github != null) {
                file = yield ((!) github).write_github_share_file(project.project_id, pin, invitation);
            } else {
                var exported = yield api.export_project_recovery_token(project.project_id, pin, "share");
                file = exported.recovery_token;
            }
            if (file.strip() == "") throw new IOError.FAILED("The file was empty.");
        } catch (Error e) {
            file = "";
            stop_with("Couldn't make the project's file, so there is nothing to send yet. Try again. (%s)".printf(e.message));
            return;
        }
        stage = InviteStage.SEND;
        changed();
        if (!watched && invites) {
            ended("%s Send them the file from their ⋮ menu, in Sharing.".printf(GitHubSharingText.invited(login, outcome)));
        }
    }

    private void next_step() {
        step++;
        changed();
    }

    private void stop_with(string problem) {
        note = problem;
        stage = InviteStage.ASK;
        changed();
        if (!watched) ended("%s: %s".printf(project.label, problem));
    }

    // Opens the page, then carries on once they've done what it asks.
    public async void open_setup_page(IUriLauncher launcher) {
        if (setup == null || !((!) setup).url.has_prefix("https://github.com/")) return;
        try {
            launcher.launch(((!) setup).url);
        } catch (Error e) {
            note = "Couldn't open the browser. Go to %s.".printf(((!) setup).url);
            changed();
        }
        if (waiting) return;
        waiting = true;
        for (var i = 0; i < SETUP_POLLS; i++) {
            Timeout.add(setup_poll_ms, open_setup_page.callback);
            yield;
            if (!watched || stage != InviteStage.ALLOW) break;
            try {
                var now = yield ((!) github).set_up_github_repository(project.project_id);
                if (!watched || stage != InviteStage.ALLOW) break;
                if (now.outcome == "ready") {
                    waiting = false;
                    yield start(typed, password);
                    return;
                }
                if (now.outcome != ((!) setup).outcome || now.url != ((!) setup).url) {
                    setup = now;
                    note = GitHubSharingText.setup_needed(now);
                    changed();
                }
            } catch (Error e) {
                continue; // a check that failed says nothing about what they did
            }
        }
        waiting = false;
    }

    public string message() {
        // The file takes care of the invitation, unless it couldn't name it.
        var by_hand = invitation == 0 && GitHubSharingText.has_to_accept(outcome) ? repository : "";
        return GitHubSharingText.share_message(project.name, by_hand, encrypted);
    }
}

}
