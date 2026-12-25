using GLib;

namespace HolderLinuxTests {

private class FakeGitHubApi : MainControllerFakeApi, HolderLinux.IGitHubSharingApi {
    public Gee.ArrayList<string> calls = new Gee.ArrayList<string>();
    public string login = "alice";
    public string repository = "alice/notes";
    public string access = "admin";
    public bool automatic = false;
    public string sign_in_status = "pending";
    public string outcome = "invited";
    public string? failure = null;
    public bool held = false;
    public HolderLinux.GitHubRemovalResult removal = new HolderLinux.GitHubRemovalResult("removed", false, 2);
    public HolderLinux.GitHubContributorList people = new HolderLinux.GitHubContributorList();
    public HolderLinux.GitHubDeviceList devices = new HolderLinux.GitHubDeviceList();
    public HolderLinux.GitHubDeviceRequests requests = new HolderLinux.GitHubDeviceRequests();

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
    public async HolderLinux.GitHubSignInState start_github_sign_in() throws Error {
        yield answer("sign-in");
        return attempt();
    }
    public async HolderLinux.GitHubSignInState get_github_sign_in(string attempt_id) throws Error {
        return attempt();
    }
    public async HolderLinux.GitHubSignInState cancel_github_sign_in(string attempt_id) throws Error {
        calls.add("cancel-sign-in");
        sign_in_status = "cancelled";
        return attempt();
    }
    private HolderLinux.GitHubSignInState attempt() {
        return new HolderLinux.GitHubSignInState("a1", sign_in_status, "WDJB-MJHT", "https://github.com/login/device",
                                                 sign_in_status == "expired" ? "The code ran out." : "");
    }
    public async HolderLinux.GitHubProjectSharing get_github_sharing(string project_id) throws Error {
        yield answer("sharing " + project_id);
        return new HolderLinux.GitHubProjectSharing(repository, access, automatic);
    }
    public async void set_github_automatic_approval(string project_id, bool enabled) throws Error {
        yield answer("automatic %s".printf(enabled.to_string()));
        automatic = enabled;
    }
    public async HolderLinux.GitHubContributorList list_github_contributors(string project_id) throws Error {
        yield answer("people " + project_id);
        return people;
    }
    public HolderLinux.GitHubSetupResult setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    public async HolderLinux.GitHubSetupResult set_up_github_repository(string project_id) throws Error {
        yield answer("set up " + project_id);
        if (setup.outcome == "ready") {
            listed = SharingFixture.project(project_id, "Local", "plain", "git@github.com:%s.git".printf(setup.repository));
        }
        return setup;
    }
    public int64 invitation_id = 40;
    public async HolderLinux.GitHubInvitationResult invite_github_contributor(string project_id,
                                                                              string login) throws Error {
        yield answer("invite " + login);
        return new HolderLinux.GitHubInvitationResult(
            outcome, HolderLinux.GitHubSharingText.has_to_accept(outcome) ? invitation_id : 0);
    }
    public async string write_github_share_file(string project_id, string pin, int64 invitation_id) throws Error {
        var exported = yield export_project_recovery_token(project_id, pin);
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
        if (refused_syncs-- > 0) {
            calls.add("refused");
            return new HolderLinux.GitSyncResult(
                new HolderLinux.GitPullPhase(true, "failed", 0, 0, "access denied"), false,
                new HolderLinux.GitPushResult(project_id, "", "", "not_attempted", 0, 0, "", "", ""));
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
    public async string remove_github_leftover_device(string project_id, int64 deploy_key_id) throws Error {
        yield answer("remove-device " + deploy_key_id.to_string());
        return "removed";
    }
    public async HolderLinux.GitHubDeviceList list_github_devices(string project_id) throws Error {
        yield answer("devices " + project_id);
        return devices;
    }
    public async string remove_github_device(string project_id, int64 deploy_key_id) throws Error {
        yield answer("remove-given " + deploy_key_id.to_string());
        return "removed";
    }
    public async HolderLinux.GitHubDeviceRequests get_github_device_requests() throws Error {
        yield answer("known-requests");
        return requests;
    }
    public async HolderLinux.GitHubDeviceRequests check_github_device_requests() throws Error {
        yield answer("requests");
        return requests;
    }
    public async HolderLinux.GitHubApprovalResult approve_github_device_request(HolderLinux.GitHubDeviceRequest request) throws Error {
        yield answer("approve %d".printf(request.issue_number));
        return new HolderLinux.GitHubApprovalResult("added", "approve", "bob");
    }
    public async string decline_github_device_request(HolderLinux.GitHubDeviceRequest request) throws Error {
        yield answer("decline %d".printf(request.issue_number));
        return "declined";
    }
    public HolderLinux.Project? listed = null;
    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        if (listed == null) return yield base.list_projects();
        var projects = new Gee.ArrayList<HolderLinux.Project>();
        projects.add((!) listed);
        return projects;
    }
    public int64 sent_for = -1;
    public async HolderLinux.GitHubSentRequest read_github_sent_request(string project_id, string text) throws Error {
        yield answer("read " + text);
        var node = new Json.Node(Json.NodeType.OBJECT);
        node.set_object(new Json.Object());
        return new HolderLinux.GitHubSentRequest("Bob's laptop", "SHA256:sent", node);
    }
    public async HolderLinux.GitHubApprovalResult add_github_sent_device(string project_id,
                                                                         HolderLinux.GitHubSentRequest request,
                                                                         int64 account_id) throws Error {
        yield answer("add-sent");
        sent_for = account_id;
        return new HolderLinux.GitHubApprovalResult(outcome == "not_added" ? "not_added" : "added",
                                                    outcome == "not_added" ? "not_allowed" : "approve", "bob");
    }
    public HolderLinux.GitHubDeviceAccess device_access = new HolderLinux.GitHubDeviceAccess("not_asked");
    public async HolderLinux.GitHubDeviceAccess get_github_device_access(string project_id) throws Error {
        yield answer("access " + project_id);
        return device_access;
    }
    public async HolderLinux.GitHubDeviceAccess request_github_device_access(string project_id) throws Error {
        yield answer("ask " + project_id);
        device_access = new HolderLinux.GitHubDeviceAccess("waiting", 7, "SHA256:mine");
        return device_access;
    }
    public async string get_github_device_access_text(string project_id) throws Error {
        yield answer("text " + project_id);
        return "the request";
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

private class SharingClipboard : Object, HolderLinux.ITextClipboard {
    public string text = "";
    public bool set_text(string text) {
        this.text = text;
        return true;
    }
}

private class SharingLauncher : Object, HolderLinux.IUriLauncher {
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
        people = new HolderLinux.ContributorsToolView(new HolderLinux.GitHubAccountBox(launcher, 1), picker);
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

private HolderLinux.GitHubDeviceRequest device_request(int number, bool readable = true, string project_id = "p1") {
    Json.Node? node = null;
    if (readable) {
        node = new Json.Node(Json.NodeType.OBJECT);
        node.set_object(new Json.Object());
    }
    return new HolderLinux.GitHubDeviceRequest(project_id, "alice/notes", number, 2, "bob",
                                               readable ? "Bob's <b>phone</b>" : "", readable ? "SHA256:abc" : "", false, node);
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
        "Open the attached file in Holder. I'll send you its password separately.");
    assert(saved.has_suffix("40"));

    // Its status being read again keeps what was done; another project doesn't show it.
    f.projects.splice(0, 1, { SharingFixture.project("p1", "My notes", "encrypted_git", "git@github.com:alice/notes.git") });
    f.selection.set_selected(0);
    assert(f.says(f.share.widget, "Invited carol."));
    f.selection.set_selected(2);
    assert(!f.says(f.share.widget, "Invited carol."));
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
    assert(f.clipboard.text.has_suffix("with you.\nOpen the attached file in Holder."));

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

private void fill_people(FakeGitHubApi api) {
    api.people.members.add(new HolderLinux.GitHubContributor(1, "alice", true));
    api.people.members.add(new HolderLinux.GitHubContributor(2, "bob"));
    api.people.invitations.add(new HolderLinux.GitHubInvitation(5, "carol"));
    api.people.leftover.add(new HolderLinux.GitHubLeftoverDevice(10, "dave", "Dave's laptop"));
    api.requests.pending.add(device_request(3));
    api.requests.pending.add(device_request(4, false));
    api.requests.pending.add(device_request(9, true, "p3"));
}

private void test_the_owner_manages_people_and_devices() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "bob");
    f.expect(f.people.widget, "Invited, hasn't accepted yet");
    f.expect(f.people.widget, "dave · no longer a contributor");
    // What somebody else typed is shown as it is.
    f.expect(f.people.widget, "bob asks to add Bob's <b>phone</b>.");
    f.expect(f.people.widget, "SHA256:abc");
    f.expect(f.people.widget, "bob's request #4 can't be read.");
    assert(!f.says(f.people.widget, "#9"));
    assert(wait_for_condition(() => ((!) f.button(f.people.widget, "Add")).get_sensitive()));

    f.click(f.people.widget, "Add");
    f.expect(f.people.widget, "Added Bob's <b>phone</b> for bob. It can sync now.");
    f.click(f.people.widget, "Decline");
    f.expect(f.people.widget, "Declined");
    assert(f.api.calls.contains("approve 3") && f.api.calls.contains("decline 3"));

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
    f.people.remove_leftover.begin(f.api.people.leftover[0]);
    f.expect(f.people.widget, "Removed Dave's laptop.");

    f.people.set_automatic.begin(true);
    f.expect(f.people.widget, "added automatically.");
    assert(f.api.calls.contains("automatic true"));
    f.done();
}

private void test_one_device_is_removed_by_its_key() {
    var f = new SharingFixture();
    f.api.people.members.add(new HolderLinux.GitHubContributor(1, "alice", true));
    f.api.people.leftover.add(new HolderLinux.GitHubLeftoverDevice(10, "dave", "Dave's laptop"));
    f.api.devices.devices.add(new HolderLinux.GitHubDevice(10, "Holder — Dave", "SHA256:d", "dave", "Dave's laptop"));
    f.api.devices.devices.add(new HolderLinux.GitHubDevice(11, "Holder — Bob", "SHA256:b", "bob", "Bob's phone", 5));
    f.api.devices.devices.add(new HolderLinux.GitHubDevice(12, "", "SHA256:g", "erin"));
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "Devices given access");
    f.expect(f.people.widget, "erin · can't sync; only this project still lists it");
    f.expect(f.people.widget, "bob · added ");
    // Dave's is in the list of devices left over, and only there.
    int daves = 0;
    int removes = 0;
    Gtk.Button? remove_bobs = null;
    foreach (var widget in av_descendants(f.people.widget)) {
        if (widget is Gtk.Label && ((Gtk.Label) widget).get_text() == "Dave's laptop") daves++;
        if (widget is Gtk.Button && ((Gtk.Button) widget).get_label() == "Remove" && ++removes == 2) {
            remove_bobs = (Gtk.Button) widget;
        }
    }
    assert(daves == 1 && removes == 3);
    ((!) remove_bobs).clicked();
    var asked = (!) f.people.confirming;
    assert(asked.get_heading() == "Remove Bob's phone?");
    assert(asked.get_body().has_suffix("\n\nHolder — Bob\nSHA256:b"));
    av_answer(asked, "confirm");
    f.expect(f.people.widget, "Removed Bob's phone.");
    assert(f.api.calls.contains("remove-given 11"));

    f.api.devices.devices.clear();
    f.people.refresh.begin();
    f.expect(f.people.widget, "Holder hasn't added any devices.");
    f.api.devices.records_unread = true;
    f.people.refresh.begin();
    f.expect(f.people.widget, "one may be missing");
    f.done();

    // One whose key names nobody goes by its title, whatever the project's record calls it.
    var unnamed = new HolderLinux.GitHubDevice(13, "build server", "");
    assert(HolderLinux.GitHubSharingText.device_title(unnamed) == "build server");
    assert(HolderLinux.GitHubSharingText.remove_device_question(unnamed).has_suffix("\n\nbuild server"));
}

private void test_a_removal_is_said_after_moving_to_another_project() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "SHA256:abc");
    assert(wait_for_condition(() => ((!) f.button(f.people.widget, "Remove")).get_sensitive()));
    f.api.held = true;
    f.people.remove_contributor.begin(f.api.people.members[1]);
    // One change at a time.
    assert(wait_for_condition(() => !((!) f.button(f.people.widget, "Add")).get_sensitive()));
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
    assert(!f.api.calls.contains("people p1"));
    f.api.repository = "";
    f.api.access = "";
    f.selection.set_selected(2);
    f.expect(f.people.widget, "managed where it's hosted");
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
        "Removed bob, but 1 device of theirs can still sync. Remove it below.");
    var unsure = new HolderLinux.GitHubRemovalResult("removed", false, 1, 0, false);
    assert(HolderLinux.GitHubSharingText.removed("bob", unsure).contains("couldn't check all of their devices"));
    foreach (var outcome in new string[] { "is_owner", "is_yourself", "still_there", "access_elsewhere", "unconfirmed" }) {
        assert(!HolderLinux.GitHubSharingText.removed("bob", new HolderLinux.GitHubRemovalResult(outcome)).has_prefix("Removed bob."));
    }
    var request = device_request(3);
    foreach (var decision in new string[] { "not_allowed", "edited", "changed", "unconfirmed" }) {
        var said = HolderLinux.GitHubSharingText.approved(request, new HolderLinux.GitHubApprovalResult("not_added", decision));
        assert(said.contains("wasn't added"));
    }
    foreach (var outcome in new string[] { "added_not_recorded", "added_not_closed" }) {
        var said = HolderLinux.GitHubSharingText.approved(request, new HolderLinux.GitHubApprovalResult(outcome));
        assert(said.contains("Add it again to retry."));
    }
    assert(HolderLinux.GitHubSharingText.cancelled("bob", "accepted_first").contains("now a contributor"));
    assert(HolderLinux.GitHubSharingText.device_removed("", "kept").has_prefix("Kept the device"));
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
    foreach (var call in f.api.calls) assert(call == "known-requests"); // neither tool is showing yet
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

private void test_a_request_that_was_sent_is_added() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "SHA256:abc");
    f.click(f.people.widget, "Add from a request you were sent");
    f.expect(f.people.widget, "Paste the request");
    assert(!((!) f.button(f.people.widget, "Read request")).get_sensitive());
    Gtk.TextView? box = null;
    Gtk.DropDown? whose = null;
    foreach (var widget in av_descendants(f.people.sent_request.widget)) {
        if (widget is Gtk.TextView) box = (Gtk.TextView) widget;
        if (widget is Gtk.DropDown) whose = (Gtk.DropDown) widget;
    }
    f.api.failure = "That request is for someone/else.";
    ((!) box).get_buffer().set_text("ssh-ed25519 wrong");
    f.click(f.people.widget, "Read request");
    f.expect(f.people.widget, "That request is for someone/else.");
    f.api.failure = null;

    f.click(f.people.widget, "Open file…"); // and closing the chooser changes nothing
    av_settle();
    f.expect(f.people.widget, "That request is for someone/else.");
    f.picker.path = Path.build_filename(av_temp_dir(), "sent.holder");
    try { FileUtils.set_contents((!) f.picker.path, "the message"); } catch (Error e) { assert_not_reached(); }
    f.click(f.people.widget, "Open file…");
    f.expect(f.people.widget, "Bob's laptop\nSHA256:sent");
    assert(f.api.calls.contains("read the message"));
    // Nothing is added until they say whose it is.
    assert(!((!) f.button(f.people.widget, "Add device")).get_sensitive());
    ((!) whose).set_selected(2);
    f.api.outcome = "not_added";
    f.click(f.people.widget, "Add device");
    f.expect(f.people.widget, "bob can't push to this repository, so Bob's laptop wasn't added.");
    assert(f.api.sent_for == 2 && ((!) whose).get_selected() == 2);
    ((!) whose).set_selected(3); // nobody listed
    f.api.outcome = "";
    f.click(f.people.widget, "Add device");
    f.expect(f.people.widget, "Added Bob's laptop. It can sync now.");
    assert(f.api.sent_for == 0);
    assert(f.button(f.people.widget, "Add device") == null);

    // A changed text has to be read again; another project starts afresh.
    ((!) box).get_buffer().set_text("again");
    f.click(f.people.widget, "Read request");
    f.expect(f.people.widget, "SHA256:sent");
    ((!) box).get_buffer().set_text("changed");
    assert(f.button(f.people.widget, "Add device") == null);
    f.selection.set_selected(1);
    assert(((!) box).get_buffer().get_char_count() == 0);
    f.done();
}

private HolderLinux.GitHubDeviceRequests requests_of(HolderLinux.GitHubDeviceRequest[] pending) {
    var found = new HolderLinux.GitHubDeviceRequests();
    foreach (var request in pending) found.pending.add(request);
    return found;
}

private void test_the_owner_is_told_of_new_requests() {
    var f = new SharingFixture();
    var clock = new HolderLinuxTests.TestScheduler();
    var toolbox = new HolderLinux.ToolboxPane(clock);
    var told = new Gee.ArrayList<string>();
    toolbox.device_news.connect((title, message) => { told.add(message); });
    f.api.requests = requests_of({ device_request(3) });
    toolbox.set_api_client(f.api);
    toolbox.bind_connections_context(f.selection, new GLib.ListStore(typeof(HolderLinux.CardSummary)),
                                     new Gtk.SingleSelection(null));
    var tab = toolbox.contributors_tab();
    assert(wait_for_condition(() => told.size == 1));
    assert(told[0] == "bob asks to add Bob's <b>phone</b>. (My notes) Answer in Contributors.");
    assert(tab.get_needs_attention());
    assert(!f.api.calls.contains("requests")); // GitHub isn't asked
    f.selection.set_selected(1);
    assert(!tab.get_needs_attention());
    f.selection.set_selected(0);
    assert(tab.get_needs_attention());

    // Told once each; a failed check changes nothing.
    f.api.failure = "offline";
    clock.tick_repeating();
    av_settle();
    assert(tab.get_needs_attention() && told.size == 1);
    f.api.failure = null;
    f.api.requests = requests_of({ device_request(3), device_request(4), device_request(9, true, "p3") });
    clock.tick_repeating();
    assert(wait_for_condition(() => told.size == 2));
    assert(told[1] == "2 devices are waiting to be added. Answer in Contributors.");

    // Seen in the tool, so not told again; and the dot goes with the last request.
    toolbox.contributors_tool.requests_read(requests_of({ device_request(5) }), "p1");
    assert(told.size == 2 && tab.get_needs_attention());
    toolbox.contributors_tool.requests_read(requests_of({}), "p1");
    assert(!tab.get_needs_attention());
    toolbox.set_api_client(null);
    f.done();
}

private void test_the_owner_is_told_of_removed_devices() {
    var f = new SharingFixture();
    var clock = new HolderLinuxTests.TestScheduler();
    var toolbox = new HolderLinux.ToolboxPane(clock);
    var told = new Gee.ArrayList<string>();
    toolbox.device_news.connect((title, message) => { told.add(title + ": " + message); });
    f.api.requests.removed.add(new HolderLinux.GitHubRemovedDevice("p1", "dave", "Dave's laptop", 5));
    toolbox.set_api_client(f.api);
    toolbox.bind_connections_context(f.selection, new GLib.ListStore(typeof(HolderLinux.CardSummary)),
                                     new Gtk.SingleSelection(null));
    assert(wait_for_condition(() => f.api.calls.contains("known-requests")));
    av_settle();
    assert(told.size == 0); // it was before the app opened
    f.api.requests.removed.add(new HolderLinux.GitHubRemovedDevice("p3", "bob", "", 9));
    clock.tick_repeating();
    assert(wait_for_condition(() => told.size == 1));
    assert(told[0] == "A device was removed: Removed a device from Elsewhere, as bob can't push to it any more.");
    clock.tick_repeating();
    av_settle();
    assert(told.size == 1);

    f.people.set_tool_visible(true);
    f.expect(f.people.widget, "Removed Dave's laptop from My notes, as dave can't push to it any more.");
    assert(!f.says(f.people.widget, "Elsewhere"));
    toolbox.set_api_client(null);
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
    public HolderLinux.DeviceAccessSection section;
    public Gtk.Window window = new Gtk.Window();
    public int syncs = 0;

    public AccessFixture() {
        f.api.login = "bob";
        f.api.access = "write";
        f.api.test_project_git_remote_status = "auth_failed";
        section = new HolderLinux.DeviceAccessSection(f.launcher, f.clipboard,
                                                      new HolderLinux.GitHubAccountBox(f.launcher, 1));
        section.toast_requested.connect((message) => { f.toasts.add(message); });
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

private void test_asking_the_owner_to_add_this_device() {
    var a = new AccessFixture();
    a.check();
    a.f.expect(a.section.widget, "Signed in to GitHub as bob.");
    a.f.expect(a.section.widget, "only alice can add devices");
    a.f.click(a.section.widget, "Copy request to send");
    assert(wait_for_condition(() => a.f.toasts.contains("Copied the request. Send it to alice.")));
    assert(a.f.clipboard.text == "the request");
    a.f.click(a.section.widget, "Ask alice to add this device");
    a.f.expect(a.section.widget, "request (#7) is waiting for alice");
    a.f.expect(a.section.widget, "SHA256:mine");
    assert(a.f.button(a.section.widget, "Ask alice to add this device") == null);

    a.f.api.device_access = new HolderLinux.GitHubDeviceAccess("declined", 7, "SHA256:mine");
    a.f.click(a.section.widget, "Check again");
    a.f.expect(a.section.widget, "alice declined this device's request.");
    a.f.click(a.section.widget, "Ask again");
    a.f.expect(a.section.widget, "is waiting for alice");

    // Closed as done, but only being let in shows that it was added.
    a.f.api.device_access = new HolderLinux.GitHubDeviceAccess("added", 7, "SHA256:mine");
    a.check();
    a.f.expect(a.section.widget, "GitHub still refuses this device");
    assert(a.syncs == 0);
    a.section.set_project(refused_project("git@github.com:alice/notes.git", "refused", "auth_failed"));
    a.check();
    assert(a.syncs == 0);
    a.f.api.test_project_git_remote_status = "reachable";
    a.check();
    assert(a.syncs == 1 && a.f.toasts.contains("alice added this device."));
    assert(!a.section.widget.get_visible());
    a.check();
    assert(a.syncs == 1);
    a.section.set_project(refused_project("git@github.com:alice/notes.git", ""));
    assert(!a.section.widget.get_visible());
    a.done();
}

private void test_a_removed_device_says_so() {
    var a = new AccessFixture();
    a.f.api.device_access = new HolderLinux.GitHubDeviceAccess("accepted", 7, "SHA256:mine");
    a.check();
    a.f.expect(a.section.widget, "This device can't sync any more");
    a.f.expect(a.section.widget, "This device was removed from alice/notes");
    a.f.expect(a.section.widget, "You can still push there");
    assert(!a.f.says(a.section.widget, "wasn't added"));
    // Not when they can't push either: the owner has to invite them first.
    a.f.api.access = "not_visible";
    a.check();
    a.f.expect(a.section.widget, "as this account can't push there any more");
    assert(a.f.button(a.section.widget, "Ask alice to add it again") == null);
    assert(a.f.button(a.section.widget, "Open the invitation on GitHub") == null);
    a.f.api.access = "";
    a.check();
    a.f.expect(a.section.widget, "Sign in to GitHub to see whether you can ask alice");

    a.f.api.access = "write";
    a.check();
    a.f.click(a.section.widget, "Ask alice to add it again");
    a.f.expect(a.section.widget, "request (#7) is waiting for alice");
    a.f.expect(a.section.widget, "This device can't sync yet");
    a.f.api.device_access = new HolderLinux.GitHubDeviceAccess("accepted", 7, "SHA256:mine");
    a.f.api.test_project_git_remote_status = "reachable";
    a.check();
    assert(a.syncs == 1 && a.f.toasts.contains("alice added this device."));
    a.done();
}

private void test_what_else_stops_this_device() {
    var a = new AccessFixture();
    a.f.api.access = "not_visible";
    a.check();
    a.f.expect(a.section.widget, "accept the invitation on GitHub");
    a.f.click(a.section.widget, "Open the invitation on GitHub");
    assert(a.f.launcher.uri == "https://github.com/alice/notes/invitations");
    a.f.api.failure = "Couldn't reach GitHub.";
    a.check();
    a.f.expect(a.section.widget, "Couldn't reach GitHub.");
    a.f.api.failure = null;
    a.f.api.access = "read";
    a.check();
    a.f.expect(a.section.widget, "can only read alice/notes");

    // A push GitHub refused counts, even when the repository can be read.
    a.f.api.access = "write";
    a.f.api.test_project_git_remote_status = "reachable";
    a.section.set_project(refused_project("git@github.com:alice/notes.git", "refused", "auth_failed"));
    a.check();
    a.f.expect(a.section.widget, "only alice can add devices");
    a.done();
}

private void test_a_device_is_offered_only_where_it_helps() {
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

private void test_the_sync_tool_offers_it_while_its_shown() {
    var f = new SharingFixture();
    f.api.login = "bob";
    f.api.access = "write";
    f.api.test_project_git_remote_status = "auth_failed";
    f.api.listed = refused_project();
    f.projects.splice(0, 1, { refused_project() });
    f.selection.set_selected(0);
    var tool = new HolderLinux.GitSyncToolView(false, null, f.launcher, f.clipboard, "");
    tool.set_api_client(f.api);
    tool.set_project_selection(f.selection);
    av_settle();
    assert(!f.api.calls.contains("access p1"));
    var window = new Gtk.Window();
    window.set_child(tool.widget);
    window.set_default_size(900, 700); // as wide as a tool gets, whatever the font
    window.present();
    f.expect(tool.widget, "This device can't sync yet");
    f.expect(tool.widget, "only alice can add devices");
    window.destroy();
    f.done();
}

public void register_github_sharing_tests() {
    av_add_test("/app_views/github_sharing/notices", test_the_owner_is_told_of_new_requests);
    av_add_test("/app_views/github_sharing/removed-devices", test_the_owner_is_told_of_removed_devices);
    av_add_test("/app_views/github_sharing/sent-request", test_a_request_that_was_sent_is_added);
    av_add_test("/app_views/github_sharing/ask-owner", test_asking_the_owner_to_add_this_device);
    av_add_test("/app_views/github_sharing/removed-here", test_a_removed_device_says_so);
    av_add_test("/app_views/github_sharing/refused-otherwise", test_what_else_stops_this_device);
    av_add_test("/app_views/github_sharing/not-refused", test_a_device_is_offered_only_where_it_helps);
    av_add_test("/app_views/github_sharing/sync-tool", test_the_sync_tool_offers_it_while_its_shown);
    av_add_test("/app_views/github_sharing/toolbox", test_the_toolbox_leads_between_the_two_tools);
    av_add_test("/app_views/github_sharing/join", test_opening_a_shared_project_only_asks_to_sign_in);
    av_add_test("/app_views/github_sharing/join-stopped", test_what_stops_someone_joining);
    av_add_test("/app_views/github_sharing/join-closed", test_closing_the_window_stops_joining);
    av_add_test("/app_views/github_sharing/first-time", test_a_project_only_here_is_shared_in_one_go);
    av_add_test("/app_views/github_sharing/allow-holder", test_sharing_waits_for_holder_to_be_allowed);
    av_add_test("/app_views/github_sharing/never-empty", test_nobody_is_invited_to_an_empty_project);
    av_add_test("/app_views/github_sharing/invite", test_inviting_makes_a_file_to_send);
    av_add_test("/app_views/github_sharing/retry-file", test_a_file_that_fails_is_retried_without_inviting_again);
    av_add_test("/app_views/github_sharing/not-invited", test_nobody_is_sent_a_file_they_cant_use);
    av_add_test("/app_views/github_sharing/other-hosts", test_other_projects_can_still_be_sent);
    av_add_test("/app_views/github_sharing/invite-then-move", test_an_invitation_is_said_after_moving_to_another_project);
    av_add_test("/app_views/github_sharing/sign-in", test_signing_in_with_a_code);
    av_add_test("/app_views/github_sharing/manage", test_the_owner_manages_people_and_devices);
    av_add_test("/app_views/github_sharing/one-device", test_one_device_is_removed_by_its_key);
    av_add_test("/app_views/github_sharing/remove-then-move", test_a_removal_is_said_after_moving_to_another_project);
    av_add_test("/app_views/github_sharing/not-the-owner", test_someone_who_isnt_the_owner_is_told_so);
    av_add_test("/app_views/github_sharing/words", test_the_words_for_each_outcome);
}

}
