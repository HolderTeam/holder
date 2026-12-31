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
    public string held_at = ""; // one call to hold
    public HolderLinux.GitHubRemovalResult removal = new HolderLinux.GitHubRemovalResult("removed", false, 2);
    public HolderLinux.GitHubContributorList people = new HolderLinux.GitHubContributorList();

    private async void answer(string call) throws Error {
        calls.add(call);
        do {
            Idle.add(answer.callback);
            yield;
        } while (held || call == held_at);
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

internal class SharingFilePicker : Object, HolderLinux.IFilePicker {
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
    public bool clears = true;
    public bool clears_secrets { get { return clears; } }
    public bool set_text(string text) {
        this.text = text;
        return true;
    }
}

internal class SharingLauncher : Object, HolderLinux.IUriLauncher {
    public string uri = "";
    public void launch(string uri) throws Error { this.uri = uri; }
}

internal class SharingFixture : Object {
    public FakeGitHubApi api = new FakeGitHubApi();
    public SharingFilePicker picker = new SharingFilePicker();
    public SharingClipboard clipboard = new SharingClipboard();
    public SharingLauncher launcher = new SharingLauncher();
    public HolderLinux.Project notes = project("p1", "My notes", "encrypted_git", "git@github.com:alice/notes.git");
    public HolderLinux.Project local = project("p2", "Local", "plain", null);
    public HolderLinux.Project elsewhere = project("p3", "Elsewhere", "plain", "git@example.com:alice/own.git");
    // For the sync tool, which follows the selected one.
    public GLib.ListStore projects = new GLib.ListStore(typeof(HolderLinux.Project));
    public Gtk.SingleSelection selection;
    public HolderLinux.SharingSettings sharing;
    public HolderLinux.SyncSettings sync;
    public HolderLinux.ProjectSettingsDialog dialog;
    public Gee.ArrayList<string> toasts = new Gee.ArrayList<string>();
    public Adw.Window window = new Adw.Window();

    public SharingFixture() {
        projects.append(notes);
        projects.append(local);
        projects.append(elsewhere);
        selection = new Gtk.SingleSelection(projects);
        window.set_content(new Gtk.Box(Gtk.Orientation.VERTICAL, 0));
        window.set_default_size(1000, 900);
        window.present();
    }

    // Opens the settings of one project.
    public void open(HolderLinux.Project project) {
        sharing = new HolderLinux.SharingSettings(api, project, new HolderLinux.GitHubAccountBox(launcher, 1),
                                                  picker, clipboard, launcher, 1, 1);
        sync = new HolderLinux.SyncSettings(api, project, no_access(), null, launcher, clipboard);
        sync.said.connect((message) => { toasts.add(message); });
        dialog = new HolderLinux.ProjectSettingsDialog(api, project, sharing, sync,
                                                       new HolderLinux.StorageSettings(api, project), null);
        sharing.said.connect((message) => { toasts.add(message); });
        dialog.present(window);
        assert(wait_for_condition(() => dialog.get_mapped()));
    }

    public static HolderLinux.ServerAccess no_access() {
        return new HolderLinux.ServerAccess(new HolderLinux.GitSyncController(), null);
    }

    public static HolderLinux.Project project(string id, string name, string privacy, string? remote) {
        return new HolderLinux.Project(id, name, privacy, "/tmp/" + id, 1, 1, remote);
    }

    public bool says(string text, Gtk.Widget? root = null) {
        foreach (var widget in av_descendants(root ?? window)) {
            var label = widget as Gtk.Label;
            if (label != null && ((!) label).get_mapped() && ((!) label).get_text().contains(text)) return true;
        }
        return false;
    }

    public void expect(string text, Gtk.Widget? root = null) {
        if (!wait_for_condition(() => says(text, root))) {
            Test.message("not shown: %s (calls: %s)", text, string.joinv(", ", api.calls.to_array()));
            assert_not_reached();
        }
    }

    public Gtk.Button? button(string label, Gtk.Widget? root = null) {
        foreach (var widget in av_descendants(root ?? window)) {
            var found = widget as Gtk.Button;
            if (found != null && ((!) found).get_mapped() && ((!) found).get_label() == label) return found;
        }
        return null;
    }

    public void click(string label, Gtk.Widget? root = null) {
        assert(wait_for_condition(() => button(label, root) != null && ((!) button(label, root)).get_sensitive()));
        ((!) button(label, root)).clicked();
    }

    public HolderLinux.InviteDialog invite_dialog {
        get { return (!) sharing.inviting; }
    }

    // Opens Invite Someone and sends the form.
    public void invite(string login, string password) {
        click("Invite Someone…");
        assert(wait_for_condition(() => sharing.inviting != null && invite_dialog.get_mapped() &&
                                        invite_dialog.shown_page() == "ask"));
        fill(login, password);
    }

    public void fill(string login, string password) {
        invite_dialog.who_entry.text = login;
        if (password != "") ((!) invite_dialog.password_field).entry.buffer.text = password;
        assert(invite_dialog.go_btn.sensitive);
        invite_dialog.go_btn.clicked();
    }

    // libadwaita 1.5 ignores a close while a dialog is still opening.
    public void close(Adw.Dialog open) {
        assert(wait_for_condition(() => {
            if (open.get_mapped()) open.force_close();
            return !open.get_mapped();
        }));
    }

    private MenuModel? menu_of(string login) {
        foreach (var widget in av_descendants(sharing.page)) {
            var row = widget as Adw.ActionRow;
            if (row == null || ((!) row).title != login) continue;
            foreach (var inside in av_descendants((!) row)) {
                if (inside is Gtk.MenuButton && inside.sensitive) return ((Gtk.MenuButton) inside).menu_model;
            }
        }
        return null;
    }

    // Chooses something in a person's menu.
    public void pick(string login, string label) {
        assert(wait_for_condition(() => menu_of(login) != null));
        var menu = (!) menu_of(login);
        for (var i = 0; i < menu.get_n_items(); i++) {
            var name = menu.get_item_attribute_value(i, Menu.ATTRIBUTE_LABEL, VariantType.STRING);
            if (name == null || ((!) name).get_string() != label) continue;
            var action = (!) menu.get_item_attribute_value(i, Menu.ATTRIBUTE_ACTION, VariantType.STRING);
            assert(sharing.page.activate_action_variant(
                action.get_string(), menu.get_item_attribute_value(i, Menu.ATTRIBUTE_TARGET, VariantType.STRING)));
            return;
        }
        assert_not_reached();
    }

    public int count(string call) {
        var found = 0;
        foreach (var made in api.calls) if (made == call) found++;
        return found;
    }

    public void done() {
        window.destroy();
        av_settle();
    }
}

private void test_inviting_makes_a_file_to_send() {
    var f = new SharingFixture();
    f.picker.path = Path.build_filename(av_temp_dir(), "My notes.holder");
    fill_people(f.api);
    f.open(f.notes);
    f.expect("Everyone here can read, change and delete cards.");
    f.invite("not a name", "three quiet words");
    f.expect("That isn't a GitHub username.");
    f.fill(" @erin ", "three quiet words");
    f.expect("The project file");
    f.expect("Never with the file.");
    f.expect("three quiet words");
    f.invite_dialog.password_copy_btn.clicked();
    assert(f.clipboard.text == "three quiet words");
    f.expect("Copied. Holder clears it again in a minute.");
    assert(f.invite_dialog.title == "Now Send It to erin");
    assert(f.api.calls.contains("invite erin"));
    assert(string.joinv(",", f.api.calls.to_array()).contains("people p1,invite erin,sharing p1")); // read again
    assert(f.api.last_export_pin == "three quiet words");
    f.click("Save…");
    f.expect("Saved as My notes.holder. Attach it to your message.");
    assert(f.picker.suggested == "My notes.holder");
    string saved;
    try { FileUtils.get_contents((!) f.picker.path, out saved); } catch (Error e) { assert_not_reached(); }
    assert(saved.contains("fake") && saved.has_suffix("40"));
    f.click("Copy");
    f.expect("Copied.");
    assert(f.clipboard.text ==
        "I've shared my Holder project \"My notes\" with you.\n" +
        "Open the attached file in Holder. On a computer, that's Open Shared Project… in the ☰ menu. I'll send you its password separately.");
    f.click("Done");

    // Again, for someone who lost it. Nobody is invited twice, and the password can be another.
    f.pick("carol", "Send the File Again…");
    assert(wait_for_condition(() => f.invite_dialog.title == "A File for carol"));
    assert(!f.invite_dialog.who_entry.get_mapped());
    ((!) f.invite_dialog.password_field).entry.buffer.text = "other quiet words";
    f.click("Make the File");
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to carol"));
    assert(f.api.last_export_pin == "other quiet words" && !f.api.calls.contains("invite carol"));
    f.done();
}

private void test_an_invitation_comes_with_a_password() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.open(f.notes);
    f.click("Invite Someone…");
    assert(wait_for_condition(() => f.invite_dialog.shown_page() == "ask" &&
                                    ((!) f.invite_dialog.password_field).text == f.api.made_password));
    var field = (!) f.invite_dialog.password_field;
    f.invite_dialog.who_entry.text = "erin";
    assert(f.invite_dialog.go_btn.sensitive && !field.own);
    // Nothing that Core would refuse can be sent.
    field.entry.buffer.text = "too short";
    assert(!f.invite_dialog.go_btn.sensitive);
    f.expect("Use at least 12 characters.");
    f.click("Make One for Me");
    assert(wait_for_condition(() => f.invite_dialog.go_btn.sensitive));
    // Words that come too late change neither the file nor what is shown to send.
    var used = f.api.made_password;
    f.api.made_password = "gravel harp igloo jigsaw kettle lemon";
    f.api.make_password_ms = 30;
    f.api.export_ms = 150;
    f.click("Different Words");
    f.invite_dialog.go_btn.clicked();
    f.expect(used);
    assert(f.api.last_export_pin == used);
    f.done();
}

private void test_home_is_not_shared() {
    var f = new SharingFixture();
    f.notes.can_be_shared = false;
    f.notes.is_home = true;
    f.open(f.notes);
    f.expect("Home is private to you");
    assert(f.button("Invite Someone…") == null);
    assert(f.api.calls.size == 0); // GitHub has nothing to say about it
    var asked = "";
    f.sharing.recovery_file_requested.connect(() => { asked += "file"; });
    f.sharing.new_project_requested.connect(() => { asked += "new"; });
    f.click("Save…");
    f.click("New Project…");
    assert(asked == "filenew");
    f.done();

    // Another device's.
    f = new SharingFixture();
    f.notes.can_be_shared = false;
    f.open(f.notes);
    f.expect("Home is private to you");
    assert(f.button("Save…") == null);
    f.done();
}

private void test_a_project_only_here_is_shared_in_one_go() {
    var f = new SharingFixture();
    f.api.login = "";
    f.open(f.local);
    f.expect("puts a private copy of this project on GitHub");
    f.expect("This project isn't encrypted, so GitHub can read it.");
    f.click("Invite Someone…");
    f.expect("WDJB-MJHT");
    f.api.login = "alice";
    f.api.sign_in_status = "connected";
    assert(wait_for_condition(() => f.invite_dialog.shown_page() == "ask"));
    assert(f.invite_dialog.password_field == null);
    f.api.refused_syncs = 1;
    f.fill("bob", "");
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to bob"));
    assert(!f.says("The password") && !f.clipboard.text.contains("password"));
    // Bob is only invited once there is something to find.
    var calls = string.joinv(",", f.api.calls.to_array());
    assert(calls.contains("set up p2,refused,invite bob"));
    assert(f.local.git_remote_url == "git@github.com:alice/holder-local.git");
    f.click("Done");
    // Another person needs only an invitation, and what's new sent.
    f.expect("Everyone here can read");
    f.invite("carol", "");
    assert(wait_for_condition(() => f.api.calls.contains("invite carol")));
    assert(f.count("set up p2") == 1);
    f.done();
}

private void test_sharing_waits_for_holder_to_be_allowed() {
    var f = new SharingFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    f.open(f.local);
    f.expect("your GitHub account");
    f.invite("bob", "");
    f.expect("allow Holder on your account, once");
    f.expect("choose Only select repositories and pick any one");
    assert(!f.api.calls.contains("invite bob"));
    f.click("Open GitHub");
    assert(f.launcher.uri == "https://github.com/apps/holder/installations/new");
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "alice/holder-local",
                                                    "https://github.com/settings/installations/7");
    f.expect("isn't allowed to use alice/holder-local yet");
    f.api.failure = "offline"; // for one check
    av_settle();
    f.api.failure = null;
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to bob"));
    f.done();

    // Whoever closes it meanwhile has changed their mind.
    f = new SharingFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("repository_public", "alice/holder-local",
                                                    "https://github.com/alice/holder-local/settings");
    f.open(f.local);
    f.expect("your GitHub account");
    f.invite("bob", "");
    f.expect("alice/holder-local is public");
    f.click("Open GitHub");
    f.close(f.invite_dialog);
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    av_settle();
    assert(!f.api.calls.contains("invite bob"));
    f.done();
}

private void test_nobody_is_invited_to_an_empty_project() {
    var f = new SharingFixture();
    f.open(f.local);
    f.expect("your GitHub account");
    f.api.refused_syncs = 100;
    f.invite("bob", "");
    f.expect("nobody has been invited yet. Try again. (access denied)");
    assert(!f.api.calls.contains("invite bob"));
    f.api.refused_syncs = 0;
    f.click("Invite"); // what was typed is still there
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to bob"));
    f.done();

    f = new SharingFixture();
    f.open(f.local);
    f.expect("your GitHub account");
    f.api.failure = "GitHub is down";
    f.invite("bob", "");
    f.expect("Couldn't set the project up on GitHub: GitHub is down");
    f.done();
}

private void test_a_file_that_fails_is_retried_without_inviting_again() {
    var f = new SharingFixture();
    f.open(f.notes);
    f.api.export_failure = "disk full";
    f.invite("carol", "three quiet words");
    f.expect("Couldn't make the project's file");
    f.api.export_failure = null;
    f.click("Invite");
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to carol"));
    assert(f.count("invite carol") == 1);
    // The chooser was closed, then the folder was gone: the file is kept, and can be saved after all.
    f.click("Save…");
    av_settle();
    f.picker.path = "/nowhere/again.holder";
    f.click("Save…");
    f.expect("Couldn't save the file");
    f.picker.path = Path.build_filename(av_temp_dir(), "again.holder");
    f.click("Save…");
    f.expect("Saved as again.holder.");
    f.done();
}

private void test_nobody_is_sent_a_file_they_cant_use() {
    var f = new SharingFixture();
    f.open(f.notes);
    f.api.outcome = "no_such_account";
    f.invite("nobody", "three quiet words");
    f.expect("GitHub has no account called nobody.");
    assert(f.api.last_export_pin == null);
    f.api.failure = "GitHub is limiting requests.";
    f.click("Invite");
    f.expect("GitHub is limiting requests.");
    assert(f.api.last_export_pin == null);
    f.done();
}

private void test_other_hosts_get_a_file() {
    var f = new SharingFixture();
    f.api.repository = "";
    f.api.access = "";
    f.open(f.elsewhere);
    f.expect("Its Git server decides who can open this project.");
    f.api.login = ""; // GitHub has no part in it
    f.click("Save File…");
    assert(wait_for_condition(() => f.invite_dialog.shown_page() == "ask"));
    f.click("Make the File");
    assert(wait_for_condition(() => f.invite_dialog.title == "Now Send It to Them"));
    assert(f.api.last_export_pin == "");
    f.click("Copy");
    assert(f.clipboard.text.has_suffix("with you.\nOpen the attached file in Holder. On a computer, that's Open Shared Project… in the ☰ menu."));
    f.done();

    f = new SharingFixture();
    f.api.repository = "";
    f.open(SharingFixture.project("p4", "Work", "encrypted_git", "git@gitlab.com:alice/work.git"));
    f.expect("GitLab decides who can open this project.");
    f.done();
}

private void test_inviting_carries_on_without_its_window() {
    var f = new SharingFixture();
    f.open(f.notes);
    f.expect("Everyone here can read");
    f.invite("carol", "three quiet words");
    f.api.held = true;
    assert(wait_for_condition(() => f.api.calls.contains("invite carol") || f.api.sync_project_git_calls > 0));
    f.expect("You can close this. Holder carries on.");
    f.close(f.invite_dialog);
    // Asked for again, the same one is shown.
    f.click("Invite Someone…");
    f.expect("Inviting carol");
    f.close(f.invite_dialog);
    f.close(f.dialog);
    f.api.held = false;
    assert(wait_for_condition(() => f.toasts.contains(
        "Invited carol. Send them the file from their ⋮ menu, in Sharing.")));
    assert(f.count("invite carol") == 1);
    f.done();
}

private void test_a_window_opened_later_shows_the_steps() {
    var f = new SharingFixture();
    f.open(f.notes);
    f.expect("Everyone here can read");
    f.api.held_at = "invite carol";
    f.invite("carol", "three quiet words");
    assert(wait_for_condition(() => f.api.calls.contains("invite carol")));
    f.close(f.invite_dialog);
    f.click("Invite Someone…");
    f.expect("Sending the cards", f.invite_dialog);
    assert(f.says("Making the file", f.invite_dialog));
    f.api.held_at = "";
    f.expect("Now Send It to carol", f.invite_dialog);
    f.done();
}

private void test_signing_in_with_a_code() {
    var f = new SharingFixture();
    f.api.login = "";
    f.api.access = "";
    f.open(f.notes);
    f.expect("Sign in to GitHub to see who can work on this project");
    f.click("Sign In to GitHub…");
    f.expect("WDJB-MJHT");
    f.click("Copy Code and Open GitHub");
    assert(f.launcher.uri == "https://github.com/login/device" && f.clipboard.text == "WDJB-MJHT");
    f.close(f.invite_dialog);
    assert(wait_for_condition(() => f.api.calls.contains("cancel-sign-in")));

    f.api.sign_in_status = "expired";
    f.click("Sign In to GitHub…");
    f.expect("The code ran out.");
    f.api.sign_in_status = "pending";
    f.click("Try Again");
    f.expect("WDJB-MJHT");
    f.api.login = "alice";
    f.api.access = "admin";
    f.api.sign_in_status = "connected";
    f.expect("Everyone here can read"); // and the window for the code has gone
    assert(wait_for_condition(() => !f.invite_dialog.get_mapped()));
    f.done();
}

private void fill_people(FakeGitHubApi api) {
    api.people.members.add(new HolderLinux.GitHubContributor(1, "alice", true));
    api.people.members.add(new HolderLinux.GitHubContributor(2, "bob"));
    api.people.invitations.add(new HolderLinux.GitHubInvitation(5, "carol"));
    api.people.invitations.add(new HolderLinux.GitHubInvitation(6, "frank", true));
    api.people.leftover.add(new HolderLinux.GitHubLeftoverPerson(4, "dave"));
}

private void test_the_owner_manages_people() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.open(f.notes);
    f.expect("You");
    assert(!f.says("alice"));
    f.expect("bob");
    f.expect("Invited, hasn't joined yet");
    f.expect("No longer invited, but 1 device can still sync");
    f.pick("bob", "Remove…");
    av_answer((!) f.sharing.confirming, "keep");
    av_settle();
    assert(!f.api.calls.contains("remove 2"));
    f.pick("bob", "Remove…");
    av_answer((!) f.sharing.confirming, "confirm");
    assert(wait_for_condition(() => f.toasts.contains("Removed bob and their 2 devices.")));
    f.pick("carol", "Cancel Invitation…");
    av_answer((!) f.sharing.confirming, "confirm");
    assert(wait_for_condition(() => f.api.calls.contains("cancel carol")));
    // Whoever can still sync after they left is removed in the same way.
    f.pick("dave", "Remove Their Devices…");
    assert(((!) f.sharing.confirming).get_heading() == "Remove dave?");
    av_answer((!) f.sharing.confirming, "confirm");
    assert(wait_for_condition(() => f.api.calls.contains("remove 4")));
    // One that ran out starts again with their name.
    f.pick("frank", "Invite Again…");
    assert(wait_for_condition(() => f.invite_dialog.shown_page() == "ask"));
    assert(f.invite_dialog.who_entry.text == "frank");
    f.done();
}

private void test_a_removal_is_said_after_closing() {
    var f = new SharingFixture();
    fill_people(f.api);
    f.open(f.notes);
    f.expect("bob");
    f.api.held = true;
    f.sharing.remove_person.begin(f.api.people.members[1]);
    // One change at a time.
    assert(!((!) f.button("Invite Someone…")).get_sensitive());
    f.close(f.dialog);
    f.api.held = false;
    assert(wait_for_condition(() => f.toasts.contains("Removed bob and their 2 devices.")));
    f.done();
}

private void test_someone_who_isnt_the_owner_is_told_so() {
    var f = new SharingFixture();
    f.api.login = "bob";
    f.api.access = "write";
    f.open(f.notes);
    f.expect("Only alice can invite or remove people.");
    assert(f.button("Invite Someone…") == null && !f.api.calls.contains("people p1"));
    f.done();

    f = new SharingFixture();
    f.api.login = "mallory";
    f.api.access = "not_visible";
    f.open(f.notes);
    f.expect("signed in to GitHub as mallory, which can't see alice/notes");
    f.click("Use Another Account…");
    f.expect("WDJB-MJHT");
    assert(f.api.calls.contains("sign-out"));
    f.done();

    f = new SharingFixture();
    f.api.failure = "Couldn't reach GitHub.";
    f.open(f.notes);
    f.expect("Couldn't check who this project is shared with. Couldn't reach GitHub.");
    f.api.failure = null;
    f.click("Try Again");
    f.expect("Everyone here can read");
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
        "Removed bob, but 1 device of theirs can still sync. Remove them again.");
    var unsure = new HolderLinux.GitHubRemovalResult("removed", false, 1, 0, false);
    assert(HolderLinux.GitHubSharingText.removed("bob", unsure).contains("couldn't check all of their devices"));
    foreach (var outcome in new string[] { "is_owner", "is_yourself", "still_there", "access_elsewhere", "unconfirmed" }) {
        assert(!HolderLinux.GitHubSharingText.removed("bob", new HolderLinux.GitHubRemovalResult(outcome)).has_prefix("Removed bob."));
    }
    assert(HolderLinux.GitHubSharingText.cancelled("bob", "accepted_first").contains("in the project now"));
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
    j.f.expect("Sign in, and Holder does the rest.", j.view.widget);
    assert(j.f.api.joined_with == "");
    j.f.click("Sign in to GitHub", j.view.widget);
    j.f.expect("WDJB-MJHT", j.view.widget);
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
    j.f.expect("bob hasn't been invited to this project.", j.view.widget);
    j.f.click("Look for the invitation on GitHub", j.view.widget);
    assert(j.f.launcher.uri == "https://github.com/alice/notes/invitations");
    j.f.api.join_outcome = "invitation_expired";
    j.f.click("Try again", j.view.widget);
    j.f.expect("invite bob again", j.view.widget);
    assert(j.f.button("Look for the invitation on GitHub", j.view.widget) == null);

    j.f.api.failure = "GitHub is down";
    j.f.click("Try again", j.view.widget);
    j.f.expect("GitHub is down", j.view.widget);
    j.f.api.failure = null;
    j.f.api.join_outcome = "already_in";
    j.f.api.refused_syncs = 100;
    j.f.click("Try again", j.view.widget);
    j.f.expect("the cards haven't arrived yet", j.view.widget);
    j.f.expect("access denied", j.view.widget);
    assert(j.note == null);
    j.f.api.refused_syncs = 0;
    j.f.api.fail_sync_project_git = true;
    j.f.click("Try again", j.view.widget);
    j.f.expect("sync project git failed", j.view.widget);
    j.f.api.fail_sync_project_git = false;
    j.f.click("Try again", j.view.widget);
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
    a.f.expect("GitHub won't let this project sync", a.section.widget);
    a.f.expect("Sign in as someone who can open alice/notes", a.section.widget);
    a.f.api.login = "bob";
    a.f.api.access = "write";
    a.f.api.sign_in_status = "connected";
    a.f.api.test_project_git_remote_status = "reachable";
    a.f.click("Sign in to GitHub", a.section.widget);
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
    a.f.expect("can only read alice/notes. Ask alice to invite you.", a.section.widget);
    assert(a.syncs == 0);
    a.f.api.access = "write";
    a.f.click("Check again", a.section.widget);
    assert(wait_for_condition(() => a.syncs == 1));
    a.done();
}

private void test_what_else_stops_a_project() {
    var a = new AccessFixture();
    a.check();
    a.f.expect("This account can't open alice/notes. Ask alice to invite you", a.section.widget);
    a.f.click("Look for the invitation on GitHub", a.section.widget);
    assert(a.f.launcher.uri == "https://github.com/alice/notes/invitations");
    a.f.api.failure = "Couldn't reach GitHub.";
    a.check();
    a.f.expect("Couldn't reach GitHub.", a.section.widget);
    a.f.api.failure = null;
    a.f.api.access = "admin";
    a.check();
    a.f.expect("but GitHub still refuses it", a.section.widget);
    a.f.api.access = "unknown";
    a.check();
    a.f.expect("Couldn't check what this account can do", a.section.widget);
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
    f.expect("GitHub won't let this project sync", tool.widget);
    f.expect("can only read alice/notes", tool.widget);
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
    k.f.expect("Nobody else is given access", k.keep.widget);
    k.f.expect("This project isn't encrypted, so GitHub can read it.", k.keep.widget);
    assert(!k.keep.github_btn.get_visible());
    k.f.api.sign_in_status = "connected";
    k.f.api.login = "alice";
    k.f.click("Sign in to GitHub", k.keep.widget);
    k.f.api.refused_syncs = 1;
    k.f.click("Keep it on GitHub", k.keep.widget);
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
    k.f.expect("GitHub can see the project's name, but not what's in it.", k.keep.widget);
    k.f.click("Keep it on GitHub", k.keep.widget);
    assert(wait_for_condition(() => k.problems.contains("h1:")));
    k.done();
}

private void test_keeping_safe_waits_for_holder_to_be_allowed() {
    var k = new KeepSafeFixture();
    k.f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    k.keep.refresh.begin();
    k.f.click("Keep it on GitHub", k.keep.widget);
    k.f.expect("allow Holder on your account, once", k.keep.widget);
    k.f.click("Open GitHub", k.keep.widget);
    assert(k.f.launcher.uri == "https://github.com/apps/holder/installations/new");
    assert(k.problems.size == 0);
    k.f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/holder-local");
    assert(wait_for_condition(() => k.problems.contains("p2:")));
    k.done();

    // Moving to another project stops the wait: it isn't set up behind their back.
    k = new KeepSafeFixture();
    k.f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    k.keep.refresh.begin();
    k.f.click("Keep it on GitHub", k.keep.widget);
    k.f.click("Open GitHub", k.keep.widget);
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
    k.f.expect("Signed in to GitHub as alice.", k.keep.widget);
    k.f.api.failure = "GitHub is down";
    k.f.click("Keep it on GitHub", k.keep.widget);
    k.f.expect("Couldn't set it up on GitHub: GitHub is down", k.keep.widget);
    assert(k.problems.size == 0);
    // It has a server, but the cards aren't there yet, and that's said.
    k.f.api.failure = null;
    k.f.api.refused_syncs = 100;
    k.f.click("Keep it on GitHub", k.keep.widget);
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
    av_add_test("/app_views/github_sharing/join", test_opening_a_shared_project_only_asks_to_sign_in);
    av_add_test("/app_views/github_sharing/join-stopped", test_what_stops_someone_joining);
    av_add_test("/app_views/github_sharing/join-closed", test_closing_the_window_stops_joining);
    av_add_test("/app_views/github_sharing/home", test_home_is_not_shared);
    av_add_test("/app_views/github_sharing/made-password", test_an_invitation_comes_with_a_password);
    av_add_test("/app_views/github_sharing/first-time", test_a_project_only_here_is_shared_in_one_go);
    av_add_test("/app_views/github_sharing/allow-holder", test_sharing_waits_for_holder_to_be_allowed);
    av_add_test("/app_views/github_sharing/never-empty", test_nobody_is_invited_to_an_empty_project);
    av_add_test("/app_views/github_sharing/invite", test_inviting_makes_a_file_to_send);
    av_add_test("/app_views/github_sharing/retry-file", test_a_file_that_fails_is_retried_without_inviting_again);
    av_add_test("/app_views/github_sharing/not-invited", test_nobody_is_sent_a_file_they_cant_use);
    av_add_test("/app_views/github_sharing/other-hosts", test_other_hosts_get_a_file);
    av_add_test("/app_views/github_sharing/invite-then-close", test_inviting_carries_on_without_its_window);
    av_add_test("/app_views/github_sharing/steps-again", test_a_window_opened_later_shows_the_steps);
    av_add_test("/app_views/github_sharing/sign-in", test_signing_in_with_a_code);
    av_add_test("/app_views/github_sharing/manage", test_the_owner_manages_people);
    av_add_test("/app_views/github_sharing/remove-then-close", test_a_removal_is_said_after_closing);
    av_add_test("/app_views/github_sharing/not-the-owner", test_someone_who_isnt_the_owner_is_told_so);
    av_add_test("/app_views/github_sharing/words", test_the_words_for_each_outcome);
}

}
