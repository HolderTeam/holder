using GLib;

namespace HolderLinuxTests {

private const string GS_KEY = "ssh-ed25519 AAAAFAKEKEY alice@laptop";
// GitLab's own published host key.
private const string GS_GITLAB =
    "gitlab.com ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";
internal const string GS_STRANGER =
    "git.example.com ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";

// The key in a line of known_hosts.
internal string gs_key_in(string line) {
    return line.substring(line.index_of(" ") + 1);
}

// Runs nothing: it writes a made key's public half.
internal class GuidedSetupCommands : HolderLinux.GitSyncService {
    // Whether this device already has a key for the server.
    public bool known = false;
    public bool makes_key = true;

    public override async HolderLinux.GitCommandResult run_command(string[] argv) {
        if (argv[0] == "ssh-keygen" && known) return new HolderLinux.GitCommandResult(0, GS_STRANGER);
        return new HolderLinux.GitCommandResult(1, "");
    }

    public override async HolderLinux.GitCommandResult generate_ssh_key(string email, string key_path) {
        try {
            if (makes_key) FileUtils.set_contents(key_path + ".pub", GS_KEY + "\n");
        } catch (FileError e) {
            assert_not_reached();
        }
        return new HolderLinux.GitCommandResult(0, "");
    }
}

private class GuidedSetupFixture : Object {
    public GuidedSetupCommands commands = new GuidedSetupCommands();
    public string home_folder = av_temp_dir();
    public HolderLinux.ServerAccess access;
    public FakeGitHubApi api = new FakeGitHubApi();
    public SharingLauncher launcher = new SharingLauncher();
    public SharingClipboard clipboard = new SharingClipboard();
    public HolderLinux.GuidedSetup setup = new HolderLinux.GuidedSetup(1, 1);
    public HolderLinux.GitHubAccountBox account;
    public HolderLinux.KeepSafeDialog dialog;
    public Adw.Window window = new Adw.Window();
    public Gee.ArrayList<string> connected = new Gee.ArrayList<string>();

    public GuidedSetupFixture() {
        var shelf = new Gee.ArrayList<HolderLinux.Project>();
        shelf.add(project("garden", "Garden", "encrypted_git"));
        shelf.add(project("home", "Home", "encrypted_git"));
        shelf[1].is_home = true;
        shelf.add(project("work", "Work & Notes", "plain"));
        shelf.add(project("bob", "Allotment", "encrypted_git", "git@github.com:bob/allotment.git"));
        shelf[3].sync = new HolderLinux.ProjectSyncState(null, 900);
        api.shelf = shelf;
        access = new HolderLinux.ServerAccess(new HolderLinux.GitSyncController(commands), home_folder);
        account = new HolderLinux.GitHubAccountBox(launcher, 1);
        account.set_api_client(api);
        setup.set_api_client(api);
        setup.project_connected.connect((id) => { connected.add(id); });
        window.set_default_size(900, 800);
        window.present();
        open();
    }

    private static HolderLinux.Project project(string id, string name, string privacy, string? remote = null) {
        return new HolderLinux.Project(id, name, privacy, "/tmp/" + id, 1, 1, remote);
    }

    public void open() {
        dialog = new HolderLinux.KeepSafeDialog(setup, account, access, launcher, clipboard);
        dialog.present(window);
    }

    public void expect_page(string tag) {
        if (!wait_for_condition(() => dialog.shown_page() == tag, 5000)) {
            Test.message("on %s, not %s (calls: %s)", dialog.shown_page(), tag, string.joinv(", ", api.calls.to_array()));
            assert_not_reached();
        }
    }

    public bool says(string text) {
        foreach (var widget in av_descendants(dialog)) {
            var label = widget as Gtk.Label;
            if (label != null && ((!) label).get_mapped() && ((!) label).get_text().contains(text)) return true;
        }
        return false;
    }

    public void expect(string text) {
        if (!wait_for_condition(() => says(text), 5000)) {
            Test.message("not shown: %s (calls: %s)", text, string.joinv(", ", api.calls.to_array()));
            assert_not_reached();
        }
    }

    public Gtk.CheckButton? tick(string name) {
        foreach (var widget in av_descendants(dialog)) {
            var row = widget as Adw.ActionRow;
            if (row != null && ((!) row).title == name) return ((!) row).activatable_widget as Gtk.CheckButton;
        }
        return null;
    }

    public void choose(string row_title) {
        foreach (var widget in av_descendants(dialog)) {
            var row = widget as Adw.ActionRow;
            if (row != null && ((!) row).title.has_prefix(row_title)) {
                ((!) row).activated();
                return;
            }
        }
        assert_not_reached();
    }

    public void type_address(string project, string address) {
        foreach (var widget in av_descendants(dialog)) {
            var row = widget as Adw.EntryRow;
            if (row != null && ((!) row).title == project) {
                ((!) row).text = address;
                return;
            }
        }
        assert_not_reached();
    }

    public string? address_of(string project) {
        foreach (var widget in av_descendants(dialog)) {
            var row = widget as Adw.EntryRow;
            if (row != null && ((!) row).title == project) return ((!) row).text;
        }
        return null;
    }

    // To the page of a server that has this device's key.
    public PretendGitServer server(string row_title, string typed) {
        var it = new PretendGitServer();
        api.server = it;
        var folder = Path.build_filename(home_folder, ".ssh");
        DirUtils.create_with_parents(folder, 0700);
        try { FileUtils.set_contents(Path.build_filename(folder, "id_ed25519.pub"), GS_KEY); }
        catch (FileError e) { assert_not_reached(); }
        choose(row_title);
        dialog.place_entry.text = typed;
        assert(dialog.place_btn.sensitive);
        return it;
    }

    public string known_hosts() {
        string text = "";
        try { FileUtils.get_contents(Path.build_filename(home_folder, ".ssh", "known_hosts"), out text); }
        catch (FileError e) { return ""; }
        return text;
    }

    public void to_projects() {
        dialog.github_btn.clicked();
        expect_page("projects");
    }

    public void start() {
        to_projects();
        dialog.start_btn.clicked();
        expect_page("run");
    }

    public void finish() {
        assert(wait_for_condition(() => !setup.running, 5000));
    }

    public string work_done() {
        string[] done = {};
        foreach (var call in api.calls) {
            if (call.has_prefix("set up ") || call.has_prefix("sync ") || call.has_prefix("push ") || call.has_prefix("clear ")) done += call;
        }
        return string.joinv(", ", done);
    }

    public HolderLinux.SafeStage stage(string id) {
        foreach (var item in setup.projects) {
            if (item.project.project_id == id) return item.stage;
        }
        assert_not_reached();
    }
}

private void test_every_encrypted_project_is_kept_safe() {
    var f = new GuidedSetupFixture();
    f.to_projects();
    assert(f.setup.projects[0].project.is_home);
    assert(f.tick("Home").active && !f.tick("Home").sensitive);
    assert(f.tick("Garden").active && f.tick("Garden").sensitive);
    // GitHub could read it, so somebody has to choose that.
    assert(!f.tick("Work & Notes").active);
    assert(f.tick("Allotment") == null);
    f.expect("Already on a server: Allotment.");
    f.dialog.start_btn.clicked();
    f.finish();
    // Home again at the end: only then does it know where Garden is.
    assert(f.work_done() == "set up home, sync home, set up garden, sync garden, sync home");
    assert(f.connected.contains("home") && f.connected.contains("garden") && f.connected.size == 2);
    assert(f.setup.home_is_safe);
    f.expect("Everything here is synced.");

    HolderLinux.Project? home = null;
    f.dialog.recovery_file_requested.connect((project) => { home = project; });
    f.dialog.continue_btn.clicked();
    f.expect_page("recovery");
    f.dialog.recovery_btn.clicked();
    assert(home != null && ((!) home).project_id == "home");
    // Cancelling the password leaves the offer where it was.
    assert(f.dialog.shown_page() == "recovery");
    f.dialog.recovery_file_saved();
    f.expect("You can lose this computer without losing your synced cards.");
    f.expect("Work & Notes");
}

private void test_only_home_is_synced_without_asking() {
    var f = only_home();
    f.dialog.github_btn.clicked();
    f.expect_page("run");
    f.expect("GitHub can see their names, but not your cards.");
    f.finish();
    assert(f.work_done() == "set up home, sync home, sync home");
    f.dialog.continue_btn.clicked();
    f.expect_page("recovery");
}

private GuidedSetupFixture only_home() {
    var f = new GuidedSetupFixture();
    f.api.shelf.remove_at(3);
    f.api.shelf.remove_at(2);
    f.api.shelf.remove_at(0);
    // Older libadwaita never says that a dialog closed which hadn't been drawn yet. A Mac may not
    // draw a window in the background, and doesn't need to.
    var frames = 0;
    f.dialog.add_tick_callback(() => { return ++frames < 3; });
    wait_for_condition(() => frames >= 3, 1000);
    return f;
}

// Closes the dialog, and only then lets the answer come that it was waiting for.
private void close_before_the_answer(GuidedSetupFixture f) {
    var closed = false;
    f.dialog.closed.connect(() => { closed = true; });
    f.dialog.force_close();
    assert(wait_for_condition(() => closed, 5000));
    assert(f.api.late_answers == 0);
    f.api.slow = false;
    assert(wait_for_condition(() => f.api.late_answers > 0, 5000));
    av_settle();
    assert(f.work_done() == "");
}

private void test_nothing_is_sent_once_the_dialog_is_closed() {
    // While Holder asks who is signed in.
    var f = only_home();
    f.api.slow = true;
    f.dialog.github_btn.clicked();
    assert(f.dialog.shown_page() == "start");
    close_before_the_answer(f);

    // While the server is being tried.
    f = only_home();
    var server = f.server("GitLab", "alice");
    f.api.slow = true;
    f.dialog.place_btn.clicked();
    close_before_the_answer(f);
    assert(server.full.size == 0);
}

private void test_another_place_chosen_meanwhile_counts() {
    var f = only_home();
    f.dialog.github_btn.clicked();
    f.dialog.show_place(true);
    av_settle();
    assert(f.dialog.shown_page() == "gitlab" && f.work_done() == "");
}

private void test_ticks_decide_what_leaves_the_device() {
    var f = new GuidedSetupFixture();
    f.to_projects();
    assert(f.work_done() == "");
    f.tick("Garden").active = false;
    f.tick("Work & Notes").active = true;
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.work_done() == "set up home, sync home, set up work, sync work, sync home");
}

private void test_signing_in_comes_first_when_needed() {
    var f = new GuidedSetupFixture();
    f.api.login = "";
    f.dialog.github_btn.clicked();
    f.expect_page("sign-in");
    f.expect("WDJB-MJHT");
    f.dialog.open_code_btn.clicked();
    assert(f.clipboard.text == "WDJB-MJHT" && f.launcher.uri == "https://github.com/login/device");
    f.api.sign_in_status = "expired";
    f.expect("The code ran out.");
    assert(f.dialog.retry_code_btn.visible && !f.dialog.open_code_btn.visible);
    f.api.sign_in_status = "pending";
    f.dialog.retry_code_btn.clicked();
    f.expect("WDJB-MJHT");
    f.api.login = "alice";
    f.api.sign_in_status = "connected";
    f.expect_page("projects");
    assert(f.work_done() == "");
}

private void test_closing_the_dialog_gives_up_the_code() {
    var f = new GuidedSetupFixture();
    f.api.login = "";
    f.dialog.github_btn.clicked();
    f.expect("WDJB-MJHT");
    f.dialog.force_close();
    assert(wait_for_condition(() => f.api.calls.contains("cancel-sign-in"), 5000));
}

private void test_one_failure_does_not_stop_the_others() {
    var f = new GuidedSetupFixture();
    f.api.broken.add("garden");
    f.to_projects();
    f.tick("Work & Notes").active = true;
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.stage("garden") == HolderLinux.SafeStage.FAILED && f.stage("work") == HolderLinux.SafeStage.SYNCED);
    f.expect("Still only on this device.\nGitHub is down.");
    f.expect("2 of 3 synced.");
    assert(f.dialog.again_btn.visible);
    f.api.broken.clear();
    f.api.calls.clear();
    f.dialog.again_btn.clicked();
    f.finish();
    assert(f.work_done() == "set up garden, sync garden, sync home");
    assert(!f.dialog.again_btn.visible);
}

private void test_no_recovery_file_until_home_is_synced() {
    var f = new GuidedSetupFixture();
    f.api.wont_sync.add("home");
    f.start();
    f.finish();
    assert(f.stage("home") == HolderLinux.SafeStage.SYNC_LATER && !f.setup.home_is_safe);
    f.expect("Holder tries again by itself.");
    f.dialog.continue_btn.clicked();
    f.expect_page("done");
    f.expect("Home isn't synced yet.");

    var other = new GuidedSetupFixture();
    other.api.broken.add("home");
    other.start();
    other.finish();
    assert(!other.setup.home_is_safe && other.stage("garden") == HolderLinux.SafeStage.SYNCED);
    assert(other.work_done() == "set up home, set up garden, sync garden");
}

private void test_github_is_asked_for_permission_once() {
    var f = new GuidedSetupFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    f.start();
    f.expect("allow Holder on your account, once");
    assert(!f.dialog.skip_btn.visible && !f.dialog.continue_btn.sensitive);
    // Nothing is checked before they've been to GitHub.
    var waited = false;
    Timeout.add(30, () => { waited = true; return Source.REMOVE; });
    assert(wait_for_condition(() => waited));
    assert(f.work_done() == "set up home");
    f.dialog.allow_btn.clicked();
    assert(f.launcher.uri == "https://github.com/apps/holder/installations/new");
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/home");
    f.finish();
    assert(f.setup.home_is_safe && !f.dialog.allow_btn.get_mapped());

    // Allowed before, but Holder asks for more since.
    var older = new GuidedSetupFixture();
    older.api.setup = new HolderLinux.GitHubSetupResult("permissions_needed", "", "https://github.com/settings/installations/7");
    older.start();
    older.expect("review the new permissions and accept them");
    older.dialog.allow_btn.clicked();
    assert(older.launcher.uri == "https://github.com/settings/installations/7");
    // Another request, on the same page.
    older.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "alice/home", "https://github.com/settings/installations/7");
    older.expect("isn't allowed to use alice/home yet");
    older.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/home");
    older.finish();
    assert(older.setup.home_is_safe);
}

private void test_a_project_github_wont_take_can_be_skipped() {
    var f = new GuidedSetupFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("repository_public", "alice/home", "https://github.com/alice/home/settings");
    f.start();
    f.expect("alice/home is public");
    assert(f.dialog.skip_btn.visible);
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/garden");
    f.dialog.skip_btn.clicked();
    f.finish();
    assert(f.stage("home") == HolderLinux.SafeStage.FAILED && f.stage("garden") == HolderLinux.SafeStage.SYNCED);
}

private void test_closing_stops_waiting_for_github_but_not_the_work() {
    var f = new GuidedSetupFixture();
    f.api.setup = new HolderLinux.GitHubSetupResult("app_needed", "", "https://github.com/apps/holder/installations/new");
    f.start();
    f.expect("allow Holder on your account");
    f.dialog.force_close();
    assert(!f.setup.running && f.setup.needs == null);

    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/home");
    f.open();
    f.to_projects();
    f.api.held = true;
    f.dialog.start_btn.clicked();
    f.dialog.force_close();
    assert(f.setup.running);
    f.open();
    assert(f.dialog.shown_page() == "run");
    f.api.held = false;
    f.finish();
    assert(f.setup.home_is_safe);
    f.expect("Everything here is synced.");
}

private void test_nothing_left_still_offers_the_recovery_file() {
    var f = new GuidedSetupFixture();
    f.start();
    f.finish();
    f.dialog.force_close();
    f.api.shelf.remove_at(2);
    f.api.calls.clear();
    f.open();
    f.to_projects();
    f.expect("Every project here already has a server.");
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.work_done() == "sync home");
    f.dialog.continue_btn.clicked();
    f.expect_page("recovery");
}

private void test_homes_last_sync_can_be_what_fails() {
    var f = new GuidedSetupFixture();
    f.start();
    f.finish();
    f.dialog.force_close();
    f.api.wont_sync.add("home");
    f.open();
    f.expect("Some of your cards are only on this computer.");
    f.api.shelf.remove_at(2);
    f.dialog.force_close();
    f.open();
    f.expect("All your projects have a copy on a server.");
    f.to_projects();
    f.dialog.start_btn.clicked();
    f.finish();
    // Home has no row, as it was sent before.
    f.expect("Home couldn't sync just now.");
    f.expect("access denied");
    assert(!f.says("Everything here is synced.") && f.dialog.again_btn.visible);
    f.api.wont_sync.clear();
    f.dialog.again_btn.clicked();
    f.finish();
    f.expect("Everything here is synced.");
    assert(!f.dialog.again_btn.visible);
}

private void test_an_address_is_not_a_copy() {
    var f = new GuidedSetupFixture();
    f.api.shelf.remove_at(2);
    f.api.wont_sync.add("garden");
    f.start();
    f.finish();
    assert(f.stage("garden") == HolderLinux.SafeStage.SYNC_LATER && f.dialog.again_btn.visible);
    // Not even once it has pulled, which works from an empty repository.
    f.api.shelf[0].sync = new HolderLinux.ProjectSyncState(null, null, 900);
    f.dialog.force_close();
    f.api.calls.clear();
    f.open();
    f.expect("All your projects have a server, but some haven't been sent there yet.");
    f.to_projects();
    f.dialog.start_btn.clicked();
    f.finish();
    f.expect("0 of 1 synced.");
    f.dialog.continue_btn.clicked();
    f.expect_page("recovery");
    f.dialog.recovery_file_saved();
    f.expect("Nothing was sent from this computer yet.");
    assert(!f.says("All Set"));

    f.api.wont_sync.clear();
    f.dialog.force_close();
    f.api.calls.clear();
    f.open();
    f.to_projects();
    f.dialog.start_btn.clicked();
    f.finish();
    // It has its repository, so it isn't given another.
    assert(f.work_done() == "sync garden, sync home");
    f.expect("Everything here is synced.");
}

private void test_losing_the_daemon_ends_the_work() {
    var f = new GuidedSetupFixture();
    f.api.held = true;
    f.start();
    f.expect("Getting its repository ready…");
    f.setup.set_api_client(null);
    f.expect("Holder was interrupted.");
    assert(!f.says("Getting its repository ready…") && !f.dialog.again_btn.visible);
    f.api.held = false;
}

private void test_gitlab_makes_every_repository() {
    var f = new GuidedSetupFixture();
    var server = f.server("GitLab", " @alice ");
    f.dialog.key_btn.clicked();
    assert(f.clipboard.text == GS_KEY && f.launcher.uri == "https://gitlab.com/-/user_settings/ssh_keys");
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.expect("on your GitLab account");
    f.expect("Not encrypted, so GitLab could read its cards.");
    // Asking whether it lets Holder in puts nothing there.
    assert(f.work_done() == "" && server.full.size == 0);
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.work_done() == "push home, sync home, push garden, sync garden, sync home");
    assert(server.full.contains("git@gitlab.com:alice/holder-home-home.git"));
    assert(server.full.contains("git@gitlab.com:alice/holder-garden-garden.git") && server.full.size == 2);
    assert(f.setup.home_is_safe && f.connected.size == 2);
}

private void test_gitlab_is_known_by_its_own_key() {
    var f = new GuidedSetupFixture();
    var server = f.server("GitLab", "alice");
    server.trouble = "unknown_server";
    server.key = gs_key_in(GS_STRANGER);
    f.dialog.place_btn.clicked();
    f.expect("without GitLab's key");
    assert(!f.dialog.trust_btn.visible && f.known_hosts() == "");

    server.key = gs_key_in(GS_GITLAB);
    f.dialog.place_btn.clicked();
    assert(wait_for_condition(() => f.known_hosts() == GS_GITLAB + "\n", 5000));
}

private void test_a_wrong_gitlab_name_can_be_put_right() {
    var f = new GuidedSetupFixture();
    var server = f.server("GitLab", "not a name");
    f.dialog.place_btn.clicked();
    f.expect("doesn't look like a GitLab username");
    server.makes_repositories = false;
    f.dialog.place_entry.text = "alise";
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.dialog.start_btn.clicked();
    f.expect_page("gitlab");
    f.expect("Check that the username is yours.");
    assert(f.dialog.place_entry.text == "alise");
    // It has no server, so it doesn't look as if it had.
    assert(f.work_done() == "push home, clear home" && f.api.shelf[1].is_only_here);
}

private void test_another_server_is_trusted_only_when_asked() {
    var f = new GuidedSetupFixture();
    var server = f.server("Another Git Server", "https://git.example.com/alice");
    f.dialog.place_btn.clicked();
    f.expect("That's a web address");
    f.dialog.place_entry.text = "git@git.example.com:alice/notes.git";
    f.dialog.place_btn.clicked();
    f.expect("the address of one repository");
    f.dialog.place_entry.text = "somewhere";
    f.dialog.place_btn.clicked();
    f.expect("doesn't look like an account's address");

    server.trouble = "unknown_server";
    server.key = gs_key_in(GS_STRANGER);
    f.dialog.place_entry.text = "git@git.example.com:alice/";
    f.dialog.place_btn.clicked();
    f.expect("SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU");
    assert(f.dialog.trust_btn.visible && !f.dialog.place_btn.sensitive && f.known_hosts() == "");
    // Another address isn't the server that was asked about.
    f.dialog.place_entry.text = "git@elsewhere.example:alice";
    assert(!f.dialog.trust_btn.visible);
    f.dialog.place_entry.text = "git@git.example.com:alice";
    f.dialog.place_btn.clicked();
    assert(wait_for_condition(() => f.dialog.trust_btn.visible, 5000));
    server.trouble = "auth_failed";
    f.dialog.trust_btn.clicked();
    f.expect("The server didn't let Holder in.");
    assert(f.known_hosts() == GS_STRANGER + "\n");
    server.trouble = "";
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.expect("Not encrypted, so whoever runs the server could read its cards, and so could anyone");
}

private void test_a_changed_server_is_never_offered() {
    var f = new GuidedSetupFixture();
    var server = f.server("Another Git Server", "git@git.example.com:alice");
    server.trouble = "server_changed";
    f.commands.known = true;
    server.key = gs_key_in(GS_STRANGER);
    f.dialog.place_btn.clicked();
    f.expect("Someone may be pretending to be it.");
    assert(!f.dialog.trust_btn.visible);

    server.trusted_elsewhere = true;
    f.dialog.place_btn.clicked();
    f.expect("already trusted its new key on another of your devices");
    assert(!f.dialog.trust_btn.visible && !f.says("pretending") && f.known_hosts() == "");
}

private void test_a_push_that_worked_is_believed_over_its_report() {
    var f = new GuidedSetupFixture();
    f.server("Another Git Server", "git@git.example.com:alice").misreports = true;
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.work_done() == "push home, sync home, push garden, sync garden, sync home");
    f.expect("Everything here is synced.");
}

private void test_repositories_can_be_made_by_hand() {
    var f = new GuidedSetupFixture();
    var server = f.server("Another Git Server", "git@git.example.com:alice");
    server.makes_repositories = false;
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.dialog.start_btn.clicked();
    f.expect_page("by-hand");
    assert(f.work_done() == "push home, clear home");
    f.type_address("Garden", "git@git.example.com:alice/garden.git");
    assert(!f.dialog.addresses_btn.sensitive);
    f.type_address("Home", "https://git.example.com/alice/home");
    assert(f.dialog.addresses_btn.sensitive);
    f.dialog.addresses_btn.clicked();
    f.expect("That's a web address");
    f.type_address("Home", "git@git.example.com:alice/home.git");
    server.empty.add("git@git.example.com:alice/home.git");
    // Somebody else's cards aren't mixed with these.
    server.full.add("git@git.example.com:alice/garden.git");
    f.api.calls.clear();
    f.dialog.addresses_btn.clicked();
    f.expect_page("run");
    f.finish();
    assert(f.stage("home") == HolderLinux.SafeStage.SYNCED && f.stage("garden") == HolderLinux.SafeStage.FAILED);
    f.expect("already has something in it");
    assert(f.work_done() == "sync home, sync home" && f.setup.home_is_safe);

    // The wrong address can be put right, without asking about Home again.
    f.dialog.addresses_again_btn.clicked();
    f.expect_page("by-hand");
    assert(f.address_of("Garden") == "git@git.example.com:alice/garden.git" && f.address_of("Home") == null);
    f.type_address("Garden", "git@git.example.com:alice/garden2.git");
    server.empty.add("git@git.example.com:alice/garden2.git");
    f.dialog.addresses_btn.clicked();
    f.expect_page("run");
    f.finish();
    f.expect("Everything here is synced.");
    assert(!f.dialog.addresses_again_btn.visible);

    // GitHub, chosen after all, doesn't use what was typed.
    f.dialog.force_close();
    f.api.calls.clear();
    f.open();
    f.start();
    f.finish();
    assert(f.work_done() == "sync home");
}

private void test_a_lost_connection_is_not_a_refusal() {
    foreach (var trouble in new string[] { "network_error", "gone" }) {
        var f = new GuidedSetupFixture();
        var server = f.server("Another Git Server", "git@git.example.com:alice");
        server.after_push = trouble;
        server.misreports = true;
        f.dialog.place_btn.clicked();
        f.expect_page("projects");
        f.dialog.start_btn.clicked();
        f.finish();
        f.expect_page("run");
        f.expect(trouble == "gone" ? "The daemon is gone." : "Couldn't reach the server.");
        assert(!f.setup.refused && f.stage("home") == HolderLinux.SafeStage.FAILED);
        assert(f.api.shelf[1].git_remote_url == null);
        // The repository was made, so trying again finds it.
        server.trouble = server.after_push = "";
        f.dialog.again_btn.clicked();
        f.finish();
        f.expect("Everything here is synced.");
    }
}

private void test_a_saved_address_without_a_repository_is_made_again() {
    var f = new GuidedSetupFixture();
    f.server("Another Git Server", "git@git.example.com:alice");
    f.api.shelf[1].git_remote_url = "git@git.example.com:alice/holder-home-home.git";
    f.dialog.place_btn.clicked();
    f.expect_page("projects");
    f.dialog.start_btn.clicked();
    f.finish();
    assert(f.work_done().has_prefix("push home, sync home"));
    f.expect("Everything here is synced.");
}

private void test_a_server_with_words_of_its_own_can_be_used() {
    var f = new GuidedSetupFixture();
    var server = f.server("Another Git Server", "git@git.example.com:alice");
    assert(!f.dialog.own_btn.visible);
    server.trouble = "unknown_error";
    f.dialog.place_btn.clicked();
    assert(wait_for_condition(() => f.dialog.own_btn.visible, 5000));
    server.trouble = "";
    f.dialog.own_btn.clicked();
    f.expect_page("projects");
    f.dialog.start_btn.clicked();
    f.expect_page("by-hand");
    f.expect("Tell Holder where each project goes.");
    f.type_address("Home", "git@git.example.com:alice/home.git");
    server.empty.add("git@git.example.com:alice/home.git");
    f.dialog.addresses_btn.clicked();
    f.finish();
    assert(f.work_done() == "sync home, sync home");
}

private void test_a_new_computer_is_let_in() {
    var f = new GuidedSetupFixture();
    var server = f.api.server = new PretendGitServer();
    var home = f.api.shelf[1];
    home.git_remote_url = "git@git.example.com:alice/home.git";
    server.full.add((!) home.git_remote_url);
    server.trouble = "unknown_server";
    server.key = gs_key_in(GS_STRANGER);
    f.dialog.force_close();
    string problem = "";
    var asked = false;
    f.access.check_repository.begin(f.api, "home", (!) home.git_remote_url, (obj, res) => {
        try { problem = f.access.check_repository.end(res); }
        catch (Error e) { assert_not_reached(); }
        asked = true;
    });
    assert(wait_for_condition(() => asked, 5000));
    var dialog = new HolderLinux.LetInDialog(f.api, f.access, home, problem, f.launcher, f.clipboard);
    var let_in = false;
    dialog.let_in.connect(() => { let_in = true; });
    dialog.present(f.window);
    assert(wait_for_condition(() => dialog.get_mapped(), 5000));
    assert(dialog.trust_btn.visible && !dialog.continue_btn.sensitive && f.known_hosts() == "");
    server.trouble = "auth_failed";
    dialog.trust_btn.clicked();
    assert(wait_for_condition(() => dialog.continue_btn.sensitive, 5000));
    assert(!dialog.trust_btn.visible && f.known_hosts() == GS_STRANGER + "\n" && !let_in);
    DirUtils.create_with_parents(Path.build_filename(f.home_folder, ".ssh"), 0700);
    dialog.key_btn.clicked();
    assert(wait_for_condition(() => dialog.key_btn.label == "Copy", 5000));
    dialog.key_btn.clicked();
    assert(f.clipboard.text == GS_KEY);
    server.trouble = "";
    dialog.continue_btn.clicked();
    assert(wait_for_condition(() => let_in, 5000));
    dialog.force_close();
}

private void test_a_key_is_made_when_there_is_none() {
    var f = new GuidedSetupFixture();
    f.api.server = new PretendGitServer();
    f.choose("Another Git Server");
    f.dialog.place_entry.text = "git@git.example.com:alice";
    f.expect("It doesn't have one yet");
    assert(!f.dialog.place_btn.sensitive);
    f.commands.makes_key = false;
    f.dialog.key_btn.clicked();
    f.expect("Couldn't make a key");
    f.commands.makes_key = true;
    f.dialog.key_btn.clicked();
    assert(wait_for_condition(() => f.dialog.place_btn.sensitive, 5000));
    f.dialog.key_btn.clicked();
    assert(f.clipboard.text == GS_KEY && f.launcher.uri == "");
}

private void test_places_name_repositories() {
    foreach (var typed in new string[] { "alice", "@alice", "https://gitlab.com/alice/", "gitlab.com/alice" }) {
        assert(((!) HolderLinux.ServerPlace.gitlab(typed)).folder == "git@gitlab.com:alice");
    }
    foreach (var bad in new string[] { "", "alice@example.com", "-alice", "a b", "a//b" }) {
        assert(HolderLinux.ServerPlace.gitlab(bad) == null);
    }
    string problem;
    var place = (!) HolderLinux.ServerPlace.at("ssh://git@example.com:2222/alice/", out problem);
    string[,] names = {
        { "Work & Notes", "holder-work-notes-p1" }, { "  ", "holder-p1" }, { "Café", "holder-caf-p1" },
        { "a234567890b234567890c234567890d23456789 e", "holder-a234567890b234567890c234567890d23456789-p1" }
    };
    for (var i = 0; i < names.length[0]; i++) {
        assert(place.address_for(new HolderLinux.Project("p1", names[i, 0], "plain", "/tmp/p1", 1, 1))
            == "ssh://git@example.com:2222/alice/%s.git".printf(names[i, 1]));
    }
}

public void register_keep_safe_dialog_tests() {
    var prefix = "/app-views/keep-safe/";
    av_add_test(prefix + "everything", test_every_encrypted_project_is_kept_safe);
    av_add_test(prefix + "only-home", test_only_home_is_synced_without_asking);
    av_add_test(prefix + "closed-meanwhile", test_nothing_is_sent_once_the_dialog_is_closed);
    av_add_test(prefix + "other-place-meanwhile", test_another_place_chosen_meanwhile_counts);
    av_add_test(prefix + "ticks", test_ticks_decide_what_leaves_the_device);
    av_add_test(prefix + "sign-in", test_signing_in_comes_first_when_needed);
    av_add_test(prefix + "close-sign-in", test_closing_the_dialog_gives_up_the_code);
    av_add_test(prefix + "failure", test_one_failure_does_not_stop_the_others);
    av_add_test(prefix + "home-first", test_no_recovery_file_until_home_is_synced);
    av_add_test(prefix + "permission", test_github_is_asked_for_permission_once);
    av_add_test(prefix + "skip", test_a_project_github_wont_take_can_be_skipped);
    av_add_test(prefix + "closing", test_closing_stops_waiting_for_github_but_not_the_work);
    av_add_test(prefix + "nothing-left", test_nothing_left_still_offers_the_recovery_file);
    av_add_test(prefix + "home-last", test_homes_last_sync_can_be_what_fails);
    av_add_test(prefix + "address-only", test_an_address_is_not_a_copy);
    av_add_test(prefix + "daemon-lost", test_losing_the_daemon_ends_the_work);
    av_add_test(prefix + "gitlab", test_gitlab_makes_every_repository);
    av_add_test(prefix + "gitlab-key", test_gitlab_is_known_by_its_own_key);
    av_add_test(prefix + "gitlab-name", test_a_wrong_gitlab_name_can_be_put_right);
    av_add_test(prefix + "another-server", test_another_server_is_trusted_only_when_asked);
    av_add_test(prefix + "changed-server", test_a_changed_server_is_never_offered);
    av_add_test(prefix + "misreported-push", test_a_push_that_worked_is_believed_over_its_report);
    av_add_test(prefix + "lost-connection", test_a_lost_connection_is_not_a_refusal);
    av_add_test(prefix + "saved-address", test_a_saved_address_without_a_repository_is_made_again);
    av_add_test(prefix + "own-words", test_a_server_with_words_of_its_own_can_be_used);
    av_add_test(prefix + "let-in", test_a_new_computer_is_let_in);
    av_add_test(prefix + "by-hand", test_repositories_can_be_made_by_hand);
    av_add_test(prefix + "make-key", test_a_key_is_made_when_there_is_none);
    av_add_test(prefix + "names", test_places_name_repositories);
}

}
