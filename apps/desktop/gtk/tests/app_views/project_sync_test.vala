using GLib;

namespace HolderLinuxTests {

// Project Settings → Sync.

private SharingFixture ps_open(HolderLinux.Project project, SharingFixture? prepared = null) {
    var f = prepared ?? new SharingFixture();
    f.api.shelf = new Gee.ArrayList<HolderLinux.Project>();
    f.api.shelf.add(project);
    f.open(project);
    f.dialog.show_category("sync");
    assert(wait_for_condition(() => f.sync.page.get_mapped()));
    return f;
}

private HolderLinux.Project ps_synced(HolderLinux.ProjectSyncState? state = null, string privacy = "encrypted_git") {
    return new HolderLinux.Project("p1", "My notes", privacy, "/tmp/p1", 1, 1, "git@github.com:alice/notes.git",
                                   state ?? new HolderLinux.ProjectSyncState(null, 900, 900));
}

private void test_sync_texts() {
    assert(HolderLinux.SyncText.server("git@github.com:alice/notes.git") == "GitHub");
    assert(HolderLinux.SyncText.server("https://gitlab.com/alice/notes.git") == "GitLab");
    assert(HolderLinux.SyncText.server("git@git.example.com:alice/notes.git") == "git.example.com");
    assert(HolderLinux.SyncText.server("/srv/notes.git") == "Git Server");
    assert(HolderLinux.SyncText.repository("git@github.com:alice/notes.git") == "alice/notes");
    assert(HolderLinux.SyncText.repository("/srv/notes.git") == "/srv/notes.git");

    var synced = ps_synced();
    assert(HolderLinux.SyncText.state(synced, 930) == "Synced just now");
    assert(HolderLinux.SyncText.state(synced, 960) == "Synced 1 minute ago");
    assert(HolderLinux.SyncText.state(synced, 900 + 7200) == "Synced 2 hours ago");
    assert(HolderLinux.SyncText.state(synced, 900 + 86400 * 3) == "Synced 3 days ago");
    assert(HolderLinux.SyncText.state(ps_synced(new HolderLinux.ProjectSyncState()), 930) == "Not synced yet");
}

private void test_the_sync_page_shows_the_server() {
    var f = ps_open(ps_synced());
    f.expect("alice/notes · Synced");
    f.expect("locked before they leave this device");

    av_button_with_label(f.sync.page, "Open").clicked();
    assert(f.launcher.uri == "https://github.com/alice/notes");
    av_button_with_label(f.sync.page, "Copy").clicked();
    assert(f.clipboard.text == "git@github.com:alice/notes.git");

    var pulls = 0;
    f.sync.pulled.connect(() => { pulls++; });
    av_button_with_label(f.sync.page, "Sync Now").clicked();
    assert(wait_for_condition(() => f.api.sync_project_git_calls == 1 && pulls == 1));
    assert(wait_for_condition(() => av_button_with_label(f.sync.page, "Sync Now").get_sensitive()));
}

private void test_a_project_only_here_offers_to_keep_it_safe() {
    var f = ps_open(SharingFixture.project("p2", "Local", "plain", null));
    assert(f.sync.summary() == "Only on this device");
    f.expect("If you lose this computer, you lose these cards.");
    var asked = false;
    f.sync.keep_safe_requested.connect(() => { asked = true; });
    av_button_with_label(f.sync.page, "Keep It Safe…").clicked();
    assert(asked);
    var helped = false;
    f.sync.help_requested.connect(() => { helped = true; });
    av_button_with_label(f.sync.page, "Read").clicked();
    assert(helped);
}

private void test_stopping_syncing_asks_first() {
    var f = ps_open(ps_synced());
    f.sync.confirm_stopping();
    ((!) f.sync.confirming).response("keep");
    av_settle();
    assert(f.api.set_project_git_remote_calls == 0);

    f.sync.confirm_stopping();
    assert(((!) f.sync.confirming).body.contains("the copy on GitHub stays there"));
    f.api.shelf.clear();
    f.api.shelf.add(SharingFixture.project("p1", "My notes", "encrypted_git", null));
    ((!) f.sync.confirming).response("stop");
    f.expect("Only on This Device");
    assert(f.api.set_project_git_remote_calls == 1 && f.api.last_git_remote_url == null);
    assert(f.sync.summary() == "Only on this device");
}

private void test_a_failed_sync_says_why() {
    var f = ps_open(ps_synced(new HolderLinux.ProjectSyncState(null, 900, 900, 0, 0, "", "", "The disk is full.")));
    f.expect("alice/notes · Couldn't sync");
    f.expect("The disk is full.");
}

private void test_two_versions_of_a_card_can_be_compared() {
    var project = ps_synced();
    project.sync.conflict_copies.add(new HolderLinux.GitConflictCopy("c2", "Plan (other)", "c1", "Plan", false));
    project.sync.conflict_copies.add(new HolderLinux.GitConflictCopy("c4", "List (other)", "c3", "List", true));
    var f = ps_open(project);
    f.expect("The original is in Trash");
    var compared = "";
    f.sync.compare_requested.connect((original_id, copy_id) => { compared = original_id + " " + copy_id; });
    av_button_with_label(f.sync.page, "Compare…").clicked();
    assert(compared == "c1 c2");
}

// Redrawing takes away the button somebody is about to press.
private void test_a_refresh_leaves_what_is_the_same() {
    var f = ps_open(ps_synced());
    av_settle();
    var button = av_button_with_label(f.sync.page, "Sync Now");
    var changes = 0;
    f.sync.changed.connect(() => { changes++; });
    f.sync.refresh.begin();
    av_settle();
    assert(av_button_with_label(f.sync.page, "Sync Now") == button && changes == 0);
}

private void test_changing_the_server() {
    var project = ps_synced();
    var f = ps_open(project);
    foreach (var web in new string[] { " https://github.com/alice/notes ", "https://GitHub.com/alice/notes.git", "http://www.github.com/alice/notes/" }) {
        assert(HolderLinux.KeepSafeText.ssh_address(web) == "git@github.com:alice/notes.git");
    }
    foreach (var kept in new string[] { "https://github.com/alice", "https://github.com.example.com/alice/notes",
                                        "https://gitlab.com/alice/notes", "git@example.com:alice/notes.git" }) {
        assert(HolderLinux.KeepSafeText.ssh_address(kept) == kept);
    }
    var server = new PretendGitServer();
    f.api.server = server;
    f.sync.change_server();
    var dialog = (!) f.sync.changing;

    dialog.address_entry.text = "https://example.com/alice/notes.git";
    dialog.connect_project.begin();
    assert(dialog.note.label.contains("web address"));

    dialog.address_entry.text = "https://github.com/alice/notes";
    dialog.connect_project.begin();
    assert(wait_for_condition(() => dialog.note.label == "That's the address it has now."));

    dialog.address_entry.text = "git@example.com:alice/new.git";
    dialog.connect_project.begin();
    assert(wait_for_condition(() => dialog.note.label.contains("no repository at that address")));
    assert(project.git_remote_url == "git@github.com:alice/notes.git");

    server.empty.add("git@example.com:alice/new.git");
    dialog.connect_project.begin();
    assert(wait_for_condition(() => project.git_remote_url == "git@example.com:alice/new.git"));
    f.expect("alice/new");
    assert(f.sync.summary() == "example.com");
}

private void test_when_syncing_now_fails() {
    var f = ps_open(ps_synced());
    f.api.fail_sync_project_git = true;
    var pulls = 0;
    f.sync.pulled.connect(() => { pulls++; });
    av_button_with_label(f.sync.page, "Sync Now").clicked();
    assert(!av_button_with_label(f.sync.page, "Sync Now").sensitive);
    assert(wait_for_condition(() => f.toasts.contains("Couldn't sync. sync project git failed")));
    assert(wait_for_condition(() => av_button_with_label(f.sync.page, "Sync Now").sensitive));
    assert(pulls == 0);
}

private void test_when_stopping_fails() {
    var f = ps_open(ps_synced());
    f.api.fail_set_project_git_remote = true;
    f.sync.confirm_stopping();
    ((!) f.sync.confirming).response("stop");
    assert(wait_for_condition(() => f.toasts.contains("Couldn't stop syncing. set project git remote failed")));
    f.expect("alice/notes · Synced");
}

private void test_a_project_github_refuses_says_so() {
    var f = new SharingFixture();
    f.api.login = "bob";
    f.api.access = "read";
    f.api.test_project_git_remote_status = "auth_failed";
    ps_open(refused_project(), f);
    f.expect("GitHub won't let this project sync");
    f.expect("can only read alice/notes");
}

private void test_addresses_name_their_server() {
    string[,] cases = {
        { "git@example.com:alice/notes.git", "example.com", "22" },
        { "example.com:notes.git", "example.com", "22" },
        { "ssh://git@example.com/alice/notes.git", "example.com", "22" },
        { "ssh://git@example.com:2222/alice/notes.git", "example.com", "2222" },
        { "ssh://git@[::1]:2222/notes.git", "::1", "2222" }
    };
    string host, port;
    for (var i = 0; i < cases.length[0]; i++) {
        assert(HolderLinux.ServerIdentity.parse_address(cases[i, 0], out host, out port));
        assert(host == cases[i, 1] && port == cases[i, 2]);
    }
    foreach (var bad in new string[] { "", "notes", "/srv/notes.git", "https://example.com/notes.git",
                                       "git@-oProxyCommand=x:notes.git", "git@-v:notes.git", "ssh://-v/notes.git" }) {
        assert(!HolderLinux.ServerIdentity.parse_address(bad, out host, out port));
    }
    // On a port of its own, known_hosts has it by another name.
    var key = gs_key_in(GS_STRANGER);
    var server = HolderLinux.ServerIdentity.from_key("git.example.com", "2222", key);
    assert(server != null && ((!) server).known_hosts_line == "[git.example.com]:2222 " + key);
    foreach (var bad in new string[] { "", "ssh-ed25519", "ssh-ed25519 ", key + " more" }) {
        assert(HolderLinux.ServerIdentity.from_key("git.example.com", "22", bad) == null);
    }
}

private const string PS_FINGERPRINT = "SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU";
private const string PS_ADDRESS = "git@git.example.com:alice/new.git";

private class ChangeServerFixture : Object {
    public FakeGitHubApi api = new FakeGitHubApi();
    public GuidedSetupCommands commands = new GuidedSetupCommands();
    public string home_folder = av_temp_dir();
    public HolderLinux.ChangeServerDialog dialog;
    public string? ended = null;
    private Adw.Window window = new Adw.Window();

    public ChangeServerFixture(int height = 700) {
        var project = ps_synced();
        api.shelf = new Gee.ArrayList<HolderLinux.Project>();
        api.shelf.add(project);
        var controller = new HolderLinux.GitSyncController(commands);
        dialog = new HolderLinux.ChangeServerDialog(api, project, controller,
            new HolderLinux.ServerAccess(controller, home_folder), new SharingLauncher(), new SharingClipboard());
        dialog.connected.connect((pulled, problem) => { ended = problem; });
        window.set_content(new Gtk.Box(Gtk.Orientation.VERTICAL, 0));
        window.set_default_size(800, height);
        window.present();
        dialog.present(window);
        dialog.address_entry.text = PS_ADDRESS;
    }

    public void answers(string status, string error = "") {
        api.test_project_git_remote_status = status;
        api.test_project_git_remote_error = error;
    }

    public void try_to_connect() {
        dialog.connect_project.begin();
    }

    public void expect(string text) {
        if (wait_for_condition(() => dialog.note.label.contains(text))) return;
        Test.message("not shown: %s, but: %s", text, dialog.note.label);
        assert_not_reached();
    }

    public bool shows_key(string fingerprint) {
        var label = av_find_label(dialog, fingerprint);
        return label != null && ((!) label).get_mapped();
    }

    public string ssh_file(string name) {
        return Path.build_filename(home_folder, ".ssh", name);
    }

    public string read(string name) {
        string text = "";
        try { FileUtils.get_contents(ssh_file(name), out text); } catch (FileError e) { return ""; }
        return text;
    }

    public void write(string name, string text) {
        DirUtils.create_with_parents(Path.build_filename(home_folder, ".ssh"), 0700);
        try { FileUtils.set_contents(ssh_file(name), text); } catch (FileError e) { assert_not_reached(); }
    }
}

private void test_why_a_server_refused_is_said_plainly() {
    string[,] cases = {
        { "auth_failed", "didn't let Holder in" },
        { "not_found", "no repository at that address" },
        { "network_error", "Couldn't reach the server" },
        { "invalid_remote_url", "doesn't look like a repository's address" },
        { "unknown_error", "it broke" }
    };
    for (var i = 0; i < cases.length[0]; i++) {
        var c = new ChangeServerFixture();
        c.answers(cases[i, 0], "it broke");
        c.try_to_connect();
        c.expect(cases[i, 1]);
        assert(c.ended == null && !c.dialog.trust_btn.visible);
        assert(c.api.set_project_git_remote_calls == 0);
    }
}

private void test_a_new_server_is_trusted_only_when_asked() {
    var c = new ChangeServerFixture();
    c.answers("unknown_server");
    c.api.test_project_git_remote_server_key = gs_key_in(GS_STRANGER);
    c.try_to_connect();
    // GitHub's own published key and its fingerprint, as a known answer.
    c.expect("hasn't connected to git.example.com before");
    assert(wait_for_condition(() => c.shows_key(PS_FINGERPRINT)));
    assert(c.dialog.trust_btn.visible && c.read("known_hosts") == "");
    // Another address isn't the server that was asked about.
    c.dialog.address_entry.text = "git@elsewhere.example:notes.git";
    assert(!c.dialog.trust_btn.visible && !c.shows_key(PS_FINGERPRINT));

    c.dialog.address_entry.text = PS_ADDRESS;
    c.try_to_connect();
    c.expect("The server's key is");
    // What's already in the file stays, even without a last newline.
    c.write("known_hosts", "old.example ssh-rsa AAAA");
    c.answers("reachable");
    c.dialog.trust_btn.clicked();
    assert(wait_for_condition(() => c.ended == ""));
    assert(c.read("known_hosts") == "old.example ssh-rsa AAAA\n" + GS_STRANGER + "\n");
}

private void test_the_question_is_in_sight_in_a_low_window() {
    var c = new ChangeServerFixture(420);
    c.answers("unknown_server");
    c.api.test_project_git_remote_server_key = gs_key_in(GS_STRANGER);
    assert(wait_for_condition(() => c.dialog.get_mapped()));
    c.try_to_connect();
    // Closing it now would look like stopping it.
    assert(!c.dialog.can_close);
    c.expect("The server's key is");
    assert(c.dialog.can_close);
    var scroll = (!) c.dialog.trust_btn.get_ancestor(typeof(Gtk.ScrolledWindow));
    assert(wait_for_condition(() => {
        Graphene.Rect bounds;
        return c.dialog.trust_btn.compute_bounds(scroll, out bounds) && bounds.size.height > 0 &&
            bounds.origin.y >= 0 && bounds.origin.y + bounds.size.height <= scroll.get_height() &&
            ((Gtk.ScrolledWindow) scroll).vadjustment.value > 0;
    }));
}

private void test_a_changed_server_is_never_trusted_here() {
    var c = new ChangeServerFixture();
    c.answers("unknown_server");
    c.commands.known = true;
    c.api.test_project_git_remote_server_key = gs_key_in(GS_STRANGER);
    c.try_to_connect();
    c.expect("has a different key from the one this device knows it by");
    assert(!c.dialog.trust_btn.visible);
    c.api.test_project_git_remote_trusted_elsewhere = true;
    c.try_to_connect();
    c.expect("already trusted its new key on another of your devices");
    assert(!c.dialog.trust_btn.visible);

    c = new ChangeServerFixture();
    c.answers("unknown_server");
    c.try_to_connect();
    c.expect("couldn't read the server's key");
    assert(!c.dialog.trust_btn.visible);
}

// A private key without its public half is someone's: it's never written over.
private void test_a_private_key_is_never_written_over() {
    var c = new ChangeServerFixture();
    c.write("id_ed25519", "mine");
    var access = new HolderLinux.ServerAccess(new HolderLinux.GitSyncController(c.commands), c.home_folder);
    string? problem = null;
    access.make_key.begin((o, r) => { problem = access.make_key.end(r); });
    assert(wait_for_condition(() => problem != null));
    assert(((!) problem).has_prefix("Couldn't make a key"));
    assert(c.read("id_ed25519") == "mine" && c.read("id_ed25519.pub") == "");
}

internal void register_project_sync_tests() {
    av_add_test("/app_views/project_sync/texts", test_sync_texts);
    av_add_test("/app_views/project_sync/server", test_the_sync_page_shows_the_server);
    av_add_test("/app_views/project_sync/only_here", test_a_project_only_here_offers_to_keep_it_safe);
    av_add_test("/app_views/project_sync/stop", test_stopping_syncing_asks_first);
    av_add_test("/app_views/project_sync/failed", test_a_failed_sync_says_why);
    av_add_test("/app_views/project_sync/versions", test_two_versions_of_a_card_can_be_compared);
    av_add_test("/app_views/project_sync/refresh", test_a_refresh_leaves_what_is_the_same);
    av_add_test("/app_views/project_sync/change", test_changing_the_server);
    av_add_test("/app_views/project_sync/sync_fails", test_when_syncing_now_fails);
    av_add_test("/app_views/project_sync/stop_fails", test_when_stopping_fails);
    av_add_test("/app_views/project_sync/refused", test_a_project_github_refuses_says_so);
    av_add_test("/app_views/project_sync/addresses", test_addresses_name_their_server);
    av_add_test("/app_views/project_sync/why_not", test_why_a_server_refused_is_said_plainly);
    av_add_test("/app_views/project_sync/trust", test_a_new_server_is_trusted_only_when_asked);
    av_add_test("/app_views/project_sync/question_in_sight", test_the_question_is_in_sight_in_a_low_window);
    av_add_test("/app_views/project_sync/changed_server", test_a_changed_server_is_never_trusted_here);
    av_add_test("/app_views/project_sync/private_key", test_a_private_key_is_never_written_over);
}

}
