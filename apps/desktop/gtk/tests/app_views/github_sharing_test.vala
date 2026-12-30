using GLib;

namespace HolderLinuxTests {

internal class PretendGitServer : Object {
    public string trouble = "";
    // Another of the person's devices trusts the key it has now.
    public bool trusted_elsewhere = false;
    public bool makes_repositories = true;
    // Says that the push which made a repository failed, as Forgejo does.
    public bool misreports = false;
    // What goes wrong once something was pushed; "gone" is the daemon itself.
    public string after_push = "";
    public Gee.ArrayList<string> empty = new Gee.ArrayList<string>();
    public Gee.ArrayList<string> full = new Gee.ArrayList<string>();

    public string answer_for(string address) {
        if (trouble != "") return trouble;
        return empty.contains(address) || full.contains(address) ? "reachable" : "not_found";
    }

    public bool push(string address) {
        if (after_push != "") trouble = after_push;
        if (!makes_repositories && !empty.contains(address)) return false;
        empty.remove(address);
        full.add(address);
        return true;
    }
}

internal class FakeGitHubApi : MainControllerFakeApi, HolderLinux.IGitHubSharingApi {
    public Gee.ArrayList<string> calls = new Gee.ArrayList<string>();
    public string login = "alice";
    public string repository = "alice/notes";
    public string access = "admin";
    public string sign_in_status = "pending";
    public string outcome = "invited";
    public string? failure = null;
    public bool held = false;
    public HolderLinux.GitHubRemovalResult removal = new HolderLinux.GitHubRemovalResult("removed", false, 2);
    public HolderLinux.GitHubContributorList people = new HolderLinux.GitHubContributorList();

    private async void answer(string call) throws Error {
        calls.add(call);
        do {
            Idle.add(answer.callback);
            yield;
        } while (held);
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
    }

    public async HolderLinux.GitHubAccountState get_github_account() throws Error {
        return new HolderLinux.GitHubAccountState(login);
    }
    public async void sign_out_of_github() throws Error {
        yield answer("sign-out");
        login = "";
        access = "";
    }
    private int attempts = 0;
    public async HolderLinux.GitHubSignInState start_github_sign_in() throws Error {
        yield answer("sign-in");
        attempts++;
        return attempt();
    }
    public async HolderLinux.GitHubSignInState get_github_sign_in(string attempt_id) throws Error {
        calls.add("check " + attempt_id);
        if (attempt_id != "a%d".printf(attempts)) throw new HolderLinux.ApiError.HTTP("That sign-in is over.");
        return attempt();
    }
    public async HolderLinux.GitHubSignInState cancel_github_sign_in(string attempt_id) throws Error {
        calls.add("cancel-sign-in");
        sign_in_status = "cancelled";
        return attempt();
    }
    private HolderLinux.GitHubSignInState attempt() {
        return new HolderLinux.GitHubSignInState("a%d".printf(attempts), sign_in_status, "WDJB-MJHT", "https://github.com/login/device",
                                                 sign_in_status == "expired" ? "The code ran out." : "");
    }
    public async HolderLinux.GitHubProjectSharing get_github_sharing(string project_id) throws Error {
        yield answer("sharing " + project_id);
        return new HolderLinux.GitHubProjectSharing(repository, access);
    }
    public async HolderLinux.GitHubContributorList list_github_contributors(string project_id) throws Error {
        yield answer("people " + project_id);
        return people;
    }
    public HolderLinux.GitHubSetupResult setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    public async HolderLinux.GitHubSetupResult set_up_github_repository(string project_id) throws Error {
        yield answer("set up " + project_id);
        if (project_id in broken) throw new HolderLinux.ApiError.HTTP("GitHub is down.");
        if (setup.outcome == "ready" && shelf != null) {
            foreach (var project in (!) shelf) {
                if (project.project_id == project_id) project.git_remote_url = "git@github.com:alice/%s.git".printf(project_id);
            }
            return setup;
        }
        if (setup.outcome == "ready") {
            listed = SharingFixture.project(project_id, "Local", "plain", "git@github.com:%s.git".printf(setup.repository));
        }
        return setup;
    }
    // Another Git server, when a test has one.
    public PretendGitServer? server = null;
    public override async HolderLinux.GitTestRemoteResult test_project_git_remote(string project_id,
                                                                                 string? remote_url = null) throws Error {
        if (server == null) return yield base.test_project_git_remote(project_id, remote_url);
        yield answer("test " + project_id);
        var it = (!) server;
        if (it.trouble == "gone") throw new HolderLinux.ApiError.HTTP("The daemon is gone.");
        return new HolderLinux.GitTestRemoteResult(project_id, remote_url ?? "", it.answer_for(remote_url ?? ""),
                                                   it.full.contains(remote_url ?? ""), "it broke", it.trusted_elsewhere);
    }
    public override async void set_project_git_remote(string project_id, string? git_remote_url) throws Error {
        yield base.set_project_git_remote(project_id, git_remote_url);
        if (server == null) return;
        calls.add("%s %s".printf(git_remote_url != null ? "save" : "clear", project_id));
        foreach (var project in (!) shelf) {
            if (project.project_id == project_id) project.git_remote_url = git_remote_url;
        }
    }
    public override async HolderLinux.GitPushResult push_project_git(string project_id, string branch = "",
                                                                    bool set_upstream = true) throws Error {
        if (server == null) return yield base.push_project_git(project_id, branch, set_upstream);
        yield answer("push " + project_id);
        var made = false;
        foreach (var project in (!) shelf) {
            if (project.project_id == project_id) made = ((!) server).push((!) project.git_remote_url);
        }
        var honest = made && !((!) server).misreports;
        return new HolderLinux.GitPushResult(project_id, "", "", honest ? "pushed" : "unknown_error", 0, 0, "", "",
                                             honest ? "" : "bad packet length");
    }
    public int64 invitation_id = 40;
    public async HolderLinux.GitHubInvitationResult invite_github_contributor(string project_id,
                                                                              string login) throws Error {
        yield answer("invite " + login);
        return new HolderLinux.GitHubInvitationResult(
            outcome, HolderLinux.GitHubSharingText.has_to_accept(outcome) ? invitation_id : 0);
    }
    public async string write_github_share_file(string project_id, string pin, int64 invitation_id) throws Error {
        var exported = yield export_project_recovery_token(project_id, pin, "share");
        return exported.recovery_token + invitation_id.to_string();
    }
    public string join_outcome = "joined";
    public string joined_with = "";
    public async string join_github_project(string project_id, string file) throws Error {
        yield answer("join " + project_id);
        joined_with = file;
        return join_outcome;
    }
    // How many times GitHub still refuses a sync.
    public int refused_syncs = 0;
    public override async HolderLinux.GitSyncResult sync_project_git(string project_id, string branch = "") throws Error {
        if (shelf != null) calls.add("sync " + project_id);
        if (refused_syncs-- > 0 || project_id in wont_sync) {
            calls.add("refused");
            return new HolderLinux.GitSyncResult(
                new HolderLinux.GitPullPhase(true, "failed", 0, 0, "access denied"), false,
                new HolderLinux.GitPushResult(project_id, "", "", "not_attempted", 0, 0, "", "", ""));
        }
        if (shelf != null) {
            foreach (var project in (!) shelf) {
                if (project.project_id == project_id) project.sync = new HolderLinux.ProjectSyncState(null, 900, 900);
            }
        }
        return yield base.sync_project_git(project_id, branch);
    }
    public async string cancel_github_invitation(string project_id, HolderLinux.GitHubInvitation invitation) throws Error {
        yield answer("cancel " + invitation.login);
        return "cancelled";
    }
    public async HolderLinux.GitHubRemovalResult remove_github_contributor(string project_id, int64 account_id) throws Error {
        yield answer("remove " + account_id.to_string());
        return removal;
    }
    public HolderLinux.Project? listed = null;
    // Several projects, for a setup that does them all.
    public Gee.ArrayList<HolderLinux.Project>? shelf = null;
    public Gee.HashSet<string> broken = new Gee.HashSet<string>();
    public Gee.HashSet<string> wont_sync = new Gee.HashSet<string>();
    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        if (shelf != null) return (!) shelf;
        if (listed == null) return yield base.list_projects();
        var projects = new Gee.ArrayList<HolderLinux.Project>();
        projects.add((!) listed);
        return projects;
    }
}

private class SharingFilePicker : Object, HolderLinux.IFilePicker {
    public string? path = null;
    public string suggested = "";

    public async File? pick_folder(Gtk.Window parent, string title) throws Error { return null; }
    public async File? pick_file(Gtk.Window parent, string title, bool images_only) throws Error {
        if (path == null) throw new Gtk.DialogError.DISMISSED("Dismissed by user");
        return File.new_for_path((!) path);
    }
    public async File? save_file(Gtk.Window parent, string title, string initial_name) throws Error {
        suggested = initial_name;
        if (path == null) throw new Gtk.DialogError.DISMISSED("Dismissed by user");
        return File.new_for_path((!) path);
    }
}

internal class SharingClipboard : Object, HolderLinux.ITextClipboard {
    public string text = "";
    public bool set_text(string text) {
        this.text = text;
        return true;
    }
}

internal class SharingLauncher : Object, HolderLinux.IUriLauncher {
    public string uri = "";
    public void launch(string uri) throws Error { this.uri = uri; }
}

private class SharingFixture : Object {
    public FakeGitHubApi api = new FakeGitHubApi();
    public SharingFilePicker picker = new SharingFilePicker();
    public SharingClipboard clipboard = new SharingClipboard();
    public SharingLauncher launcher = new SharingLauncher();
    public GLib.ListStore projects = new GLib.ListStore(typeof(HolderLinux.Project));
    public Gtk.SingleSelection selection;
    public HolderLinux.SharingToolView share;
    public HolderLinux.ContributorsToolView people;
    public Gee.ArrayList<string> toasts = new Gee.ArrayList<string>();
    public Gtk.Window window = new Gtk.Window();

    public SharingFixture() {
        projects.append(project("p1", "My notes", "encrypted_git", "git@github.com:alice/notes.git"));
        projects.append(project("p2", "Local", "plain", null));
        projects.append(project("p3", "Elsewhere", "plain", "git@example.com:alice/own.git"));
        selection = new Gtk.SingleSelection(projects);
        share = new HolderLinux.SharingToolView(new HolderLinux.ShareProjectSection(
            picker, clipboard, new HolderLinux.GitHubAccountBox(launcher, 1), launcher, 1, 1));
        people = new HolderLinux.ContributorsToolView(new HolderLinux.GitHubAccountBox(launcher, 1));
        share.toast_requested.connect((message) => { toasts.add(message); });
        people.toast_requested.connect((message) => { toasts.add(message); });
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        box.append(share.widget);
        box.append(people.widget);
        window.set_child(box);
        window.set_default_size(900, 700); // as wide as a tool gets, whatever the font
        window.present();
        share.set_api_client(api);
        share.set_project_selection(selection);
        people.set_api_client(api);
        people.set_project_selection(selection);
    }

    public static HolderLinux.Project project(string id, string name, string privacy, string? remote) {
        return new HolderLinux.Project(id, name, privacy, "/tmp/" + id, 1, 1, remote);
    }

    public bool says(Gtk.Widget root, string text) {
        foreach (var widget in av_descendants(root)) {
            var label = widget as Gtk.Label;
            if (label != null && ((!) label).get_mapped() && ((!) label).get_text().contains(text)) return true;
        }
        return false;
    }

    public void expect(Gtk.Widget root, string text) {
        if (!wait_for_condition(() => says(root, text))) {
            Test.message("not shown: %s (calls: %s)", text, string.joinv(", ", api.calls.to_array()));
            assert_not_reached();
        }
    }

    public Gtk.Button? button(Gtk.Widget root, string label) {
        foreach (var widget in av_descendants(root)) {
            var found = widget as Gtk.Button;
            if (found != null && ((!) found).get_mapped() && ((!) found).get_label() == label) return found;
        }
        return null;
    }

    public bool share_offered() {
        return ((!) ((!) people.get_actions_widget()).get_first_child()).get_visible();
    }

    public void click(Gtk.Widget root, string label) {
        assert(wait_for_condition(() => button(root, label) != null && ((!) button(root, label)).get_sensitive()));
        ((!) button(root, label)).clicked();
    }

    public void type(string login, string password) {
        foreach (var widget in av_descendants(share.widget)) {
            if (widget is Gtk.PasswordEntry) ((Gtk.PasswordEntry) widget).set_text(password);
            else if (widget is Gtk.Entry) ((Gtk.Entry) widget).set_text(login);
        }
    }

    public void done() {
        window.destroy();
        av_settle();
    }
}

private void test_inviting_makes_a_file_to_send() {
    var f = new SharingFixture();
    f.picker.path = Path.build_filename(av_temp_dir(), "My notes.holder");
    assert(f.api.calls.size == 0); // nothing is asked of GitHub until the tool is shown
    f.share.set_tool_visible(true);
    f.expect(f.share.widget, "Signed in to GitHub as alice.");
    f.expect(f.share.widget, "Invite a contributor by GitHub username.");
    assert(!((!) f.button(f.share.widget, "Share")).get_sensitive());

    f.type("not a name", "two words");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "That isn't a GitHub username.");
    f.type(" @carol ", "two words");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Invited carol.");
    f.expect(f.share.widget, "never with the file");
    assert(f.api.calls.contains("invite carol"));
    assert(f.api.last_export_pin == "two words");
    assert(f.picker.suggested == "My notes.holder");
    assert(wait_for_condition(() => f.toasts.contains("Saved My notes.holder. Send it to them.")));
    string saved;
    try { FileUtils.get_contents((!) f.picker.path, out saved); } catch (Error e) { assert_not_reached(); }
    assert(saved.contains("fake"));

    f.click(f.share.widget, "Copy message to send with it");
    assert(f.clipboard.text ==
        "I've shared my Holder project \"My notes\" with you.\n" +
        "Open the attached file in Holder. On a computer, that's Open Shared Project… in the ☰ menu. I'll send you its password separately.");
    assert(saved.has_suffix("40"));

    // Its status being read again keeps what was done; another project doesn't show it.
    f.projects.splice(0, 1, { SharingFixture.project("p1", "My notes", "encrypted_git", "git@github.com:alice/notes.git") });
    f.selection.set_selected(0);
    assert(f.says(f.share.widget, "Invited carol."));
    f.selection.set_selected(2);
    assert(!f.says(f.share.widget, "Invited carol."));
    f.done();
}

private void test_home_is_not_shared() {
    var f = new SharingFixture();
    var home = SharingFixture.project("p1", "My things", "encrypted_git", "git@github.com:alice/notes.git");
    home.can_be_shared = false;
    f.projects.splice(0, 1, { home });
    f.selection.set_selected(0);
    f.share.set_tool_visible(true);
    f.people.set_tool_visible(true);
    f.expect(f.share.widget, "Home is private to you");
    f.expect(f.people.widget, "Home is private to you");
    assert(f.button(f.share.widget, "Share") == null);
    assert(f.button(f.share.widget, "Save project file") == null);
    assert(!f.share_offered());
    f.share.share_project.send.begin();
    av_settle();
    foreach (var call in f.api.calls) assert(!call.has_prefix("invite"));
    assert(f.api.last_export_pin == null || f.api.last_export_pin == "");

    // Another project can be.
    f.selection.set_selected(2);
    assert(wait_for_condition(() => f.button(f.share.widget, "Share") != null));
    f.done();
}

private void test_a_project_only_here_is_shared_in_one_go() {
    var f = new SharingFixture();
    f.picker.path = Path.build_filename(av_temp_dir(), "Local.holder");
    f.api.login = "";
    f.share.set_tool_visible(true);
    f.selection.set_selected(1);
    f.expect(f.share.widget, "sign in, and Holder keeps a private copy");
    assert(f.button(f.share.widget, "Share") == null);
    f.api.sign_in_status = "connected";
    f.api.login = "alice";
    f.click(f.share.widget, "Sign in to GitHub");
    f.expect(f.share.widget, "Type the GitHub username");
    f.api.refused_syncs = 1;
    f.type("bob", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Invited bob.");
    assert(wait_for_condition(() => f.toasts.contains("Saved Local.holder. Send it to them.")));
    // Bob is only invited once there is something to find.
    var calls = string.joinv(",", f.api.calls.to_array());
    assert(calls.contains("set up p2,refused,invite bob"));
    assert(((HolderLinux.Project) f.projects.get_item(1)).git_remote_url == "git@github.com:alice/holder-local.git");
    // Another person needs only an invitation, and what's new sent.
    f.type("carol", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Invited carol.");
    var setups = 0;
    foreach (var call in f.api.calls) if (call == "set up p2") setups++;
    assert(setups == 1);
    f.done();
}

private void test_sharing_waits_for_holder_to_be_allowed() {
    var f = new SharingFixture();
    f.picker.path = Path.build_filename(av_temp_dir(), "Local.holder");
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    f.share.set_tool_visible(true);
    f.selection.set_selected(1);
    f.expect(f.share.widget, "Type the GitHub username");
    f.type("bob", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "allow Holder on your account, once");
    f.expect(f.share.widget, "choose Only select repositories and pick any one");
    assert(!f.api.calls.contains("invite bob"));
    f.click(f.share.widget, "Open GitHub");
    assert(f.launcher.uri == "https://github.com/apps/holder/installations/new");
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "alice/holder-local",
                                                    "https://github.com/settings/installations/7");
    f.expect(f.share.widget, "isn't allowed to use alice/holder-local yet");
    f.api.failure = "offline"; // for one check
    av_settle();
    f.api.failure = null;
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    f.expect(f.share.widget, "Invited bob.");
    assert(f.button(f.share.widget, "Open GitHub") == null);
    f.done();

    // Someone who types another name meanwhile isn't invited behind their back.
    f = new SharingFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("repository_public", "alice/holder-local",
                                                    "https://github.com/alice/holder-local/settings");
    f.share.set_tool_visible(true);
    f.selection.set_selected(1);
    f.expect(f.share.widget, "Type the GitHub username");
    f.type("bob", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "alice/holder-local is public");
    f.click(f.share.widget, "Open GitHub");
    f.type("carol", "");
    av_settle();
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    av_settle();
    assert(!f.api.calls.contains("invite bob") && !f.api.calls.contains("invite carol"));
    f.done();
}

private void test_nobody_is_invited_to_an_empty_project() {
    var f = new SharingFixture();
    f.share.set_tool_visible(true);
    f.selection.set_selected(1);
    f.expect(f.share.widget, "Type the GitHub username");
    f.api.refused_syncs = 100;
    f.type("bob", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "nobody has been invited yet. Try again. (access denied)");
    assert(!f.api.calls.contains("invite bob"));
    f.api.refused_syncs = 0;
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Invited bob.");
    f.done();

    f = new SharingFixture();
    f.share.set_tool_visible(true);
    f.selection.set_selected(1);
    f.expect(f.share.widget, "Type the GitHub username");
    f.api.failure = "GitHub is down";
    f.type("bob", "");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Couldn't set the project up on GitHub: GitHub is down");
    f.done();
}

private void test_a_file_that_fails_is_retried_without_inviting_again() {
    var f = new SharingFixture();
    f.share.set_tool_visible(true);
    f.api.export_failure = "disk full";
    f.expect(f.share.widget, "Invite a contributor");
    f.type("carol", "two words");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Couldn't make the project's file");
    assert(f.says(f.share.widget, "Invited carol."));

    f.api.export_failure = null;
    f.click(f.share.widget, "Share");
    // The chooser was closed: the file is kept, and can be saved after all.
    f.expect(f.share.widget, "The file wasn't saved.");
    int invites = 0;
    foreach (var call in f.api.calls) if (call == "invite carol") invites++;
    assert(invites == 1);
    f.picker.path = Path.build_filename(av_temp_dir(), "again.holder");
    f.click(f.share.widget, "Save the file again");
    assert(wait_for_condition(() => f.toasts.contains("Saved again.holder. Send it to them.")));
    f.done();
}

private void test_nobody_is_sent_a_file_they_cant_use() {
    var f = new SharingFixture();
    f.share.set_tool_visible(true);
    f.api.outcome = "no_such_account";
    f.expect(f.share.widget, "Invite a contributor");
    f.type("nobody", "two words");
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "GitHub has no account called nobody.");
    assert(f.api.last_export_pin == null);
    f.api.failure = "GitHub is limiting requests.";
    f.click(f.share.widget, "Share");
    f.expect(f.share.widget, "Couldn't invite nobody: GitHub is limiting requests.");
    assert(f.api.last_export_pin == null);
    f.done();
}

private void test_other_projects_can_still_be_sent() {
    var f = new SharingFixture();
    f.picker.path = Path.build_filename(av_temp_dir(), "own.holder");
    f.share.set_tool_visible(true);
    f.api.login = "";
    f.selection.set_selected(1);
    f.expect(f.share.widget, "To use another Git host");
    assert(f.button(f.share.widget, "Save project file") == null);

    f.api.repository = "";
    f.api.access = "";
    f.selection.set_selected(2);
    f.expect(f.share.widget, "someone who can already reach its repository");
    assert(!f.says(f.share.widget, "GitHub as"));
    f.click(f.share.widget, "Save project file");
    assert(wait_for_condition(() => f.toasts.contains("Saved own.holder. Send it to them.")));
    assert(f.api.last_export_pin == "");
    f.click(f.share.widget, "Copy message to send with it");
    assert(f.clipboard.text.has_suffix("with you.\nOpen the attached file in Holder. On a computer, that's Open Shared Project… in the ☰ menu."));

    // A check GitHub can't answer doesn't stop the file.
    f.api.failure = "Couldn't reach GitHub.";
    f.selection.set_selected(0);
    f.expect(f.share.widget, "Couldn't check whether you can invite someone: Couldn't reach GitHub.");
    assert(f.button(f.share.widget, "Save project file") != null);
    f.api.failure = null;
    f.api.repository = "alice/notes";
    f.api.access = "write";
    f.click(f.share.widget, "Try again");
    f.expect(f.share.widget, "Only the repository's owner can invite someone.");
    f.done();
}

private void test_an_invitation_is_said_after_moving_to_another_project() {
    var f = new SharingFixture();
    f.share.set_tool_visible(true);
    f.expect(f.share.widget, "Invite a contributor");
    f.type("carol", "two words");
    f.api.held = true;
    f.click(f.share.widget, "Share");
    assert(wait_for_condition(() => f.api.calls.contains("invite carol")));
    f.selection.set_selected(1);
    f.api.held = false;
    assert(wait_for_condition(() => f.toasts.contains("My notes: Invited carol.")));
    assert(!f.says(f.share.widget, "Invited carol."));
    assert(f.api.last_export_pin == null);
    f.done();
}

private void test_signing_in_with_a_code() {
    var f = new SharingFixture();
    f.api.login = "";
    f.api.access = "";
    f.share.set_tool_visible(true);
    f.expect(f.share.widget, "Not signed in to GitHub.");
    f.click(f.share.widget, "Sign in to GitHub");
    f.expect(f.share.widget, "WDJB-MJHT");
    f.click(f.share.widget, "Open GitHub");
    assert(f.launcher.uri == "https://github.com/login/device");
    f.click(f.share.widget, "Cancel sign-in");
    assert(wait_for_condition(() => f.api.calls.contains("cancel-sign-in")));
    f.expect(f.share.widget, "Not signed in to GitHub.");

    f.api.sign_in_status = "expired";
    f.click(f.share.widget, "Sign in to GitHub");
    f.expect(f.share.widget, "The code ran out.");

    f.api.sign_in_status = "pending";
    f.click(f.share.widget, "Sign in to GitHub");
    f.expect(f.share.widget, "WDJB-MJHT");
    f.api.login = "alice";
    f.api.access = "admin";
    f.api.sign_in_status = "connected";
    f.expect(f.share.widget, "Signed in to GitHub as alice.");
    f.expect(f.share.widget, "Invite a contributor");
    f.click(f.share.widget, "Sign out");
    f.expect(f.share.widget, "Sign in to GitHub to invite someone");
    f.done();
}

private void test_a_cancelled_sign_in_leaves_the_next_one_alone() {
    var f = new SharingFixture();
    f.api.login = "";
    f.api.access = "";
    f.share.set_tool_visible(true);
    f.click(f.share.widget, "Sign in to GitHub");
    f.expect(f.share.widget, "WDJB-MJHT");
    f.click(f.share.widget, "Cancel sign-in");
    f.api.sign_in_status = "pending";
    f.click(f.share.widget, "Sign in to GitHub");
    assert(wait_for_condition(() => f.api.calls.contains("check a2")));
    f.expect(f.share.widget, "WDJB-MJHT");
    f.api.login = "alice";
    f.api.sign_in_status = "connected";
    f.expect(f.share.widget, "Signed in to GitHub as alice.");
    f.done();
}

private void fill_people(FakeGitHubApi api) {
    api.people.members.add(new HolderLinux.GitHubContributor(1, "alice", true));
    api.people.members.add(new HolderLinux.GitHubContributor(2, "bob"));
    api.people.invitations.add(new HolderLinux.GitHubInvitation(5, "carol"));
    api.people.leftover.add(new HolderLinux.GitHubLeftoverPerson(4, "dave"));
}

private void test_the_owner_manages_people() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "bob");
    f.expect(f.people.widget, "Invited, hasn't accepted yet");
    f.expect(f.people.widget, "No longer a contributor, but 1 device can still sync");
    f.click(f.people.widget, "Remove");
    assert(f.people.confirming != null);
    av_answer((!) f.people.confirming, "keep");
    av_settle();
    assert(!f.api.calls.contains("remove 2"));
    f.click(f.people.widget, "Remove");
    av_answer((!) f.people.confirming, "confirm");
    f.expect(f.people.widget, "Removed bob and their 2 devices.");
    f.click(f.people.widget, "Cancel");
    av_answer((!) f.people.confirming, "confirm");
    f.expect(f.people.widget, "Cancelled carol's invitation.");
    // Whoever can still sync after they left is removed in the same way.
    f.api.people.members.clear();
    f.api.people.invitations.clear();
    f.people.refresh.begin();
    assert(wait_for_condition(() => !f.says(f.people.widget, "carol") || !f.says(f.people.widget, "bob")));
    assert(wait_for_condition(() => f.button(f.people.widget, "Cancel") == null));
    f.click(f.people.widget, "Remove");
    assert(((!) f.people.confirming).get_heading() == "Remove dave?");
    av_answer((!) f.people.confirming, "confirm");
    assert(wait_for_condition(() => f.api.calls.contains("remove 4")));
    f.done();
}

private void test_a_removal_is_said_after_moving_to_another_project() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "bob");
    assert(wait_for_condition(() => ((!) f.button(f.people.widget, "Remove")).get_sensitive()));
    f.api.held = true;
    f.people.remove_contributor.begin(f.api.people.members[1]);
    // One change at a time.
    assert(wait_for_condition(() => !((!) f.button(f.people.widget, "Remove")).get_sensitive()));
    f.selection.set_selected(1);
    f.api.held = false;
    assert(wait_for_condition(() => f.toasts.contains("My notes: Removed bob and their 2 devices.")));
    assert(!f.says(f.people.widget, "bob"));
    f.expect(f.people.widget, "only on this device");
    f.done();
}

private void test_someone_who_isnt_the_owner_is_told_so() {
    var f = new SharingFixture();
    f.api.access = "write";
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "Only the owner of alice/notes can manage its contributors.");
    assert(!f.share_offered());
    assert(!f.api.calls.contains("people p1"));
    f.api.repository = "";
    f.api.access = "";
    f.selection.set_selected(2);
    f.expect(f.people.widget, "managed where it's hosted");
    assert(f.share_offered());
    f.api.failure = "Couldn't reach GitHub.";
    f.selection.set_selected(0);
    f.expect(f.people.widget, "Couldn't check your access to this repository on GitHub: Couldn't reach GitHub.");
    f.done();
}

private void test_the_words_for_each_outcome() {
    var filenames = new string[,] {
        { "My notes", "My notes.holder" }, { "a/b:c", "a-b-c.holder" }, { "..", "project.holder" }
    };
    for (int i = 0; i < filenames.length[0]; i++) {
        assert(HolderLinux.GitHubSharingText.share_filename(filenames[i, 0]) == filenames[i, 1]);
    }
    assert(HolderLinux.GitHubSharingText.login_name("https://github.com/Carol-1/") == "Carol-1");
    assert(HolderLinux.GitHubSharingText.login_name("-carol") == null);
    assert(HolderLinux.GitHubSharingText.login_name("") == null);

    var left = new HolderLinux.GitHubRemovalResult("removed", false, 1, 1);
    assert(HolderLinux.GitHubSharingText.removed("bob", left) ==
        "Removed bob, but 1 device of theirs can still sync. Remove them again below.");
    var unsure = new HolderLinux.GitHubRemovalResult("removed", false, 1, 0, false);
    assert(HolderLinux.GitHubSharingText.removed("bob", unsure).contains("couldn't check all of their devices"));
    foreach (var outcome in new string[] { "is_owner", "is_yourself", "still_there", "access_elsewhere", "unconfirmed" }) {
        assert(!HolderLinux.GitHubSharingText.removed("bob", new HolderLinux.GitHubRemovalResult(outcome)).has_prefix("Removed bob."));
    }
    assert(HolderLinux.GitHubSharingText.cancelled("bob", "accepted_first").contains("now a contributor"));
}

private void test_the_toolbox_leads_between_the_two_tools() {
    var f = new SharingFixture();
    var toolbox = new HolderLinux.ToolboxPane();
    toolbox.toast_requested.connect((message) => { f.toasts.add(message); });
    var window = new Adw.Window();
    window.set_content(toolbox.widget);
    window.set_default_size(900, 700); // as wide as a tool gets, whatever the font
    window.present();
    toolbox.set_api_client(f.api);
    var cards = new GLib.ListStore(typeof(HolderLinux.CardSummary));
    toolbox.bind_connections_context(f.selection, cards, new Gtk.SingleSelection(cards));
    av_settle();
    assert(f.api.calls.size == 0); // neither tool is showing yet
    foreach (var widget in av_descendants(toolbox.widget)) {
        if (widget is Gtk.Revealer) ((Gtk.Revealer) widget).set_reveal_child(true); // it starts closed
    }
    if (toolbox.widget is Gtk.Revealer) ((Gtk.Revealer) toolbox.widget).set_reveal_child(true);
    toolbox.show_tool("sharing");
    f.expect(toolbox.sharing_tool.widget, "Invite a contributor");
    assert(!f.api.calls.contains("people p1"));
    f.click(toolbox.sharing_tool.widget, "See contributors");
    f.expect(toolbox.contributors_tool.widget, "People");
    assert(!toolbox.sharing_tool.widget.get_mapped());
    f.click(toolbox.widget, "Share project"); // in the toolbox's own action row
    assert(wait_for_condition(() => toolbox.sharing_tool.widget.get_mapped()));
    toolbox.sharing_tool.toast_requested("one");
    toolbox.contributors_tool.toast_requested("two");
    assert(f.toasts.contains("one") && f.toasts.contains("two"));
    window.destroy();
    f.done();
}

private HolderLinux.Project refused_project(string? remote = "git@github.com:alice/notes.git",
                                             string error = "refused", string push = "") {
    var sync = new HolderLinux.ProjectSyncState();
    sync.last_sync_error = error;
    sync.last_push_status = push;
    return new HolderLinux.Project("p1", "Shared", "plain", "/tmp/p1", 1, 1, remote, sync);
}

private class JoinFixture : Object {
    public SharingFixture f = new SharingFixture();
    public HolderLinux.JoinProjectView view;
    public Gtk.Window window = new Gtk.Window();
    public string? note = null;

    public JoinFixture(string login = "bob") {
        f.api.login = login;
        view = new HolderLinux.JoinProjectView(
            f.api, f.api, SharingFixture.project("p1", "Shopping", "encrypted_git", "git@github.com:alice/notes.git"),
            "the file", f.launcher, new HolderLinux.GitHubAccountBox(f.launcher, 1), 1);
        view.finished.connect((note) => { this.note = note; });
        window.set_child(view.widget);
        window.set_default_size(600, 400);
        window.present();
    }

    public void done() {
        view.close();
        window.destroy();
        f.done();
    }
}

private void test_opening_a_shared_project_only_asks_to_sign_in() {
    var j = new JoinFixture("");
    j.view.start.begin();
    j.f.expect(j.view.widget, "Sign in, and Holder does the rest.");
    assert(j.f.api.joined_with == "");
    j.f.click(j.view.widget, "Sign in to GitHub");
    j.f.expect(j.view.widget, "WDJB-MJHT");
    j.f.api.login = "bob";
    j.f.api.sign_in_status = "connected";
    j.f.api.refused_syncs = 2; // GitHub needs a moment
    assert(wait_for_condition(() => j.note != null));
    assert(j.note == "" && j.f.api.joined_with == "the file" && j.f.api.sync_project_git_calls == 1);
    j.done();

    j = new JoinFixture();
    j.f.api.join_outcome = "read_only";
    j.view.start.begin();
    assert(wait_for_condition(() => j.note != null));
    assert(((!) j.note).contains("but not change it"));
    j.done();
}

private void test_what_stops_someone_joining() {
    var j = new JoinFixture();
    j.f.api.join_outcome = "not_invited";
    j.view.start.begin();
    j.f.expect(j.view.widget, "bob hasn't been invited to this project.");
    j.f.click(j.view.widget, "Look for the invitation on GitHub");
    assert(j.f.launcher.uri == "https://github.com/alice/notes/invitations");
    j.f.api.join_outcome = "invitation_expired";
    j.f.click(j.view.widget, "Try again");
    j.f.expect(j.view.widget, "invite bob again");
    assert(j.f.button(j.view.widget, "Look for the invitation on GitHub") == null);

    j.f.api.failure = "GitHub is down";
    j.f.click(j.view.widget, "Try again");
    j.f.expect(j.view.widget, "GitHub is down");
    j.f.api.failure = null;
    j.f.api.join_outcome = "already_in";
    j.f.api.refused_syncs = 100;
    j.f.click(j.view.widget, "Try again");
    j.f.expect(j.view.widget, "the cards haven't arrived yet");
    j.f.expect(j.view.widget, "access denied");
    assert(j.note == null);
    j.f.api.refused_syncs = 0;
    j.f.api.fail_sync_project_git = true;
    j.f.click(j.view.widget, "Try again");
    j.f.expect(j.view.widget, "sync project git failed");
    j.f.api.fail_sync_project_git = false;
    j.f.click(j.view.widget, "Try again");
    assert(wait_for_condition(() => j.note == ""));
    j.done();
}

private void test_closing_the_window_stops_joining() {
    var j = new JoinFixture();
    j.f.api.held = true;
    j.view.start.begin();
    assert(wait_for_condition(() => j.f.api.calls.contains("join p1")));
    j.view.close();
    j.f.api.held = false;
    av_settle();
    assert(j.note == null && j.f.api.sync_project_git_calls == 0);
    j.done();
}

private class AccessFixture : Object {
    public SharingFixture f = new SharingFixture();
    public HolderLinux.GitHubAccessSection section;
    public Gtk.Window window = new Gtk.Window();
    public int syncs = 0;

    public AccessFixture() {
        f.api.login = "bob";
        f.api.access = "not_visible";
        f.api.test_project_git_remote_status = "auth_failed";
        section = new HolderLinux.GitHubAccessSection(f.launcher, new HolderLinux.GitHubAccountBox(f.launcher, 1));
        section.sync_requested.connect(() => { syncs++; });
        window.set_child(section.widget);
        window.set_default_size(900, 700); // as wide as a tool gets, whatever the font
        window.present();
        section.set_api_client(f.api);
        section.set_project(refused_project());
    }

    public void check() {
        bool done = false;
        section.check.begin((o, r) => { section.check.end(r); done = true; });
        assert(wait_for_condition(() => done));
    }

    public void done() {
        window.destroy();
        f.done();
    }
}

private void test_signing_in_lets_a_project_sync() {
    var a = new AccessFixture();
    a.f.api.login = "";
    a.f.api.access = "";
    a.check();
    a.f.expect(a.section.widget, "GitHub won't let this project sync");
    a.f.expect(a.section.widget, "Sign in as someone who can open alice/notes");
    a.f.api.login = "bob";
    a.f.api.access = "write";
    a.f.api.sign_in_status = "connected";
    a.f.api.test_project_git_remote_status = "reachable";
    a.f.click(a.section.widget, "Sign in to GitHub");
    assert(wait_for_condition(() => a.syncs == 1));
    assert(!a.section.widget.get_visible());
    a.check();
    assert(a.syncs == 1);
    a.done();

    // The same when only the push was refused.
    a = new AccessFixture();
    a.f.api.access = "read";
    a.f.api.test_project_git_remote_status = "reachable";
    a.section.set_project(refused_project("git@github.com:alice/notes.git", "refused", "auth_failed"));
    a.check();
    a.f.expect(a.section.widget, "can only read alice/notes. Ask alice to invite you.");
    assert(a.syncs == 0);
    a.f.api.access = "write";
    a.f.click(a.section.widget, "Check again");
    assert(wait_for_condition(() => a.syncs == 1));
    a.done();
}

private void test_what_else_stops_a_project() {
    var a = new AccessFixture();
    a.check();
    a.f.expect(a.section.widget, "This account can't open alice/notes. Ask alice to invite you");
    a.f.click(a.section.widget, "Look for the invitation on GitHub");
    assert(a.f.launcher.uri == "https://github.com/alice/notes/invitations");
    a.f.api.failure = "Couldn't reach GitHub.";
    a.check();
    a.f.expect(a.section.widget, "Couldn't reach GitHub.");
    a.f.api.failure = null;
    a.f.api.access = "admin";
    a.check();
    a.f.expect(a.section.widget, "but GitHub still refuses it");
    a.f.api.access = "unknown";
    a.check();
    a.f.expect(a.section.widget, "Couldn't check what this account can do");
    assert(a.syncs == 0);
    a.section.set_project(refused_project("git@github.com:alice/notes.git", ""));
    assert(!a.section.widget.get_visible());
    a.done();
}

private void test_access_is_asked_about_only_where_it_helps() {
    var a = new AccessFixture();
    a.f.api.calls.clear();
    var tests = a.f.api.test_project_git_remote_calls;
    a.section.set_project(refused_project("git@example.com:alice/notes.git"));
    a.check();
    a.section.set_project(refused_project("git@github.com:alice/notes.git", ""));
    a.check();
    assert(!a.section.widget.get_visible());
    assert(a.f.api.calls.size == 0 && a.f.api.test_project_git_remote_calls == tests);
    // Offline, not refused.
    a.f.api.test_project_git_remote_status = "network_error";
    a.section.set_project(refused_project());
    a.check();
    assert(!a.section.widget.get_visible() && a.f.api.calls.size == 0);
    a.done();
}

private void test_the_sync_tool_says_so_while_its_shown() {
    var f = new SharingFixture();
    f.api.login = "bob";
    f.api.access = "read";
    f.api.test_project_git_remote_status = "auth_failed";
    f.api.listed = refused_project();
    f.projects.splice(0, 1, { refused_project() });
    f.selection.set_selected(0);
    var tool = new HolderLinux.GitSyncToolView(false, null, f.launcher, f.clipboard, "");
    tool.set_api_client(f.api);
    tool.set_project_selection(f.selection);
    av_settle();
    assert(!f.api.calls.contains("sharing p1"));
    var window = new Gtk.Window();
    window.set_child(tool.widget);
    window.set_default_size(900, 700); // as wide as a tool gets, whatever the font
    window.present();
    f.expect(tool.widget, "GitHub won't let this project sync");
    f.expect(tool.widget, "can only read alice/notes");
    window.destroy();
    f.done();
}

private class KeepSafeFixture : Object {
    public SharingFixture f = new SharingFixture();
    public HolderLinux.KeepSafeSection keep;
    public Gee.ArrayList<string> problems = new Gee.ArrayList<string>();
    public Gtk.Window window = new Gtk.Window();

    public KeepSafeFixture(uint item = 1) {
        keep = new HolderLinux.KeepSafeSection(new HolderLinux.GitSyncController(), f.launcher, f.clipboard, null,
                                               new HolderLinux.GitHubAccountBox(f.launcher, 1), 1, 1);
        keep.connected.connect((project, pulled, problem) => { problems.add(project.project_id + ":" + problem); });
        window.set_child(keep.widget);
        window.set_default_size(900, 700);
        window.present();
        keep.set_api_client(f.api);
        keep.set_project((HolderLinux.Project) f.projects.get_item(item));
    }

    public void done() {
        window.destroy();
        f.done();
    }
}

private void test_keeping_a_project_safe_on_github() {
    var k = new KeepSafeFixture();
    k.f.api.login = "";
    k.keep.refresh.begin();
    k.f.expect(k.keep.widget, "Nobody else is given access");
    k.f.expect(k.keep.widget, "This project isn't encrypted, so GitHub can read it.");
    assert(!k.keep.github_btn.get_visible());
    k.f.api.sign_in_status = "connected";
    k.f.api.login = "alice";
    k.f.click(k.keep.widget, "Sign in to GitHub");
    k.f.api.refused_syncs = 1;
    k.f.click(k.keep.widget, "Keep it on GitHub");
    assert(wait_for_condition(() => k.problems.contains("p2:")));
    var calls = string.joinv(",", k.f.api.calls.to_array());
    assert(calls.contains("set up p2,refused"));
    assert(!calls.contains("invite"));
    k.done();
}

private void test_keeping_home_safe_is_offered_too() {
    var k = new KeepSafeFixture();
    var home = SharingFixture.project("h1", "Home", "encrypted_git", null);
    home.is_home = true;
    home.can_be_shared = false;
    k.keep.set_project(home);
    k.keep.refresh.begin();
    k.f.expect(k.keep.widget, "GitHub can see the project's name, but not what's in it.");
    k.f.click(k.keep.widget, "Keep it on GitHub");
    assert(wait_for_condition(() => k.problems.contains("h1:")));
    k.done();
}

private void test_keeping_safe_waits_for_holder_to_be_allowed() {
    var k = new KeepSafeFixture();
    k.f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    k.keep.refresh.begin();
    k.f.click(k.keep.widget, "Keep it on GitHub");
    k.f.expect(k.keep.widget, "allow Holder on your account, once");
    k.f.click(k.keep.widget, "Open GitHub");
    assert(k.f.launcher.uri == "https://github.com/apps/holder/installations/new");
    assert(k.problems.size == 0);
    k.f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    assert(wait_for_condition(() => k.problems.contains("p2:")));
    k.done();

    // Moving to another project stops the wait: it isn't set up behind their back.
    k = new KeepSafeFixture();
    k.f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    k.keep.refresh.begin();
    k.f.click(k.keep.widget, "Keep it on GitHub");
    k.f.click(k.keep.widget, "Open GitHub");
    k.keep.set_project(SharingFixture.project("p9", "Another", "plain", null));
    k.f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    av_settle();
    assert(k.problems.size == 0);
    assert(!k.f.api.calls.contains("set up p9"));
    k.done();
}

private void test_what_goes_wrong_keeping_a_project_safe() {
    var k = new KeepSafeFixture();
    k.keep.refresh.begin();
    k.f.expect(k.keep.widget, "Signed in to GitHub as alice.");
    k.f.api.failure = "GitHub is down";
    k.f.click(k.keep.widget, "Keep it on GitHub");
    k.f.expect(k.keep.widget, "Couldn't set it up on GitHub: GitHub is down");
    assert(k.problems.size == 0);
    // It has a server, but the cards aren't there yet, and that's said.
    k.f.api.failure = null;
    k.f.api.refused_syncs = 100;
    k.f.click(k.keep.widget, "Keep it on GitHub");
    assert(wait_for_condition(() => k.problems.contains("p2:access denied")));
    k.done();
}

public void register_github_sharing_tests() {
    av_add_test("/app_views/keep_safe/github", test_keeping_a_project_safe_on_github);
    av_add_test("/app_views/keep_safe/home", test_keeping_home_safe_is_offered_too);
    av_add_test("/app_views/keep_safe/allow-holder", test_keeping_safe_waits_for_holder_to_be_allowed);
    av_add_test("/app_views/keep_safe/problems", test_what_goes_wrong_keeping_a_project_safe);
    av_add_test("/app_views/github_sharing/refused", test_signing_in_lets_a_project_sync);
    av_add_test("/app_views/github_sharing/refused-otherwise", test_what_else_stops_a_project);
    av_add_test("/app_views/github_sharing/not-refused", test_access_is_asked_about_only_where_it_helps);
    av_add_test("/app_views/github_sharing/sync-tool", test_the_sync_tool_says_so_while_its_shown);
    av_add_test("/app_views/github_sharing/toolbox", test_the_toolbox_leads_between_the_two_tools);
    av_add_test("/app_views/github_sharing/join", test_opening_a_shared_project_only_asks_to_sign_in);
    av_add_test("/app_views/github_sharing/join-stopped", test_what_stops_someone_joining);
    av_add_test("/app_views/github_sharing/join-closed", test_closing_the_window_stops_joining);
    av_add_test("/app_views/github_sharing/home", test_home_is_not_shared);
    av_add_test("/app_views/github_sharing/first-time", test_a_project_only_here_is_shared_in_one_go);
    av_add_test("/app_views/github_sharing/allow-holder", test_sharing_waits_for_holder_to_be_allowed);
    av_add_test("/app_views/github_sharing/never-empty", test_nobody_is_invited_to_an_empty_project);
    av_add_test("/app_views/github_sharing/invite", test_inviting_makes_a_file_to_send);
    av_add_test("/app_views/github_sharing/retry-file", test_a_file_that_fails_is_retried_without_inviting_again);
    av_add_test("/app_views/github_sharing/not-invited", test_nobody_is_sent_a_file_they_cant_use);
    av_add_test("/app_views/github_sharing/other-hosts", test_other_projects_can_still_be_sent);
    av_add_test("/app_views/github_sharing/invite-then-move", test_an_invitation_is_said_after_moving_to_another_project);
    av_add_test("/app_views/github_sharing/sign-in", test_signing_in_with_a_code);
    av_add_test("/app_views/github_sharing/sign_in_again",
                test_a_cancelled_sign_in_leaves_the_next_one_alone);
    av_add_test("/app_views/github_sharing/manage", test_the_owner_manages_people);
    av_add_test("/app_views/github_sharing/remove-then-move", test_a_removal_is_said_after_moving_to_another_project);
    av_add_test("/app_views/github_sharing/not-the-owner", test_someone_who_isnt_the_owner_is_told_so);
    av_add_test("/app_views/github_sharing/words", test_the_words_for_each_outcome);
}

}
