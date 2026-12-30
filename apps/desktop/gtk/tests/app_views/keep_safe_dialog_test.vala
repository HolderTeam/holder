using GLib;

namespace HolderLinuxTests {

private class GuidedSetupFixture : Object {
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
        dialog = new HolderLinux.KeepSafeDialog(setup, account, launcher, clipboard);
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
            if (call.has_prefix("set up ") || call.has_prefix("sync ")) done += call;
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
    f.expect("All your projects have a copy online.");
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
    f.expect("Making a private repository…");
    f.setup.set_api_client(null);
    f.expect("Holder was interrupted.");
    assert(!f.says("Making a private repository…") && !f.dialog.again_btn.visible);
    f.api.held = false;
}

private void test_another_server_is_offered() {
    var f = new GuidedSetupFixture();
    var asked = 0;
    f.dialog.other_server_requested.connect(() => { asked++; });
    foreach (var widget in av_descendants(f.dialog)) {
        var row = widget as Adw.ActionRow;
        if (row != null && ((!) row).title.has_prefix("Another Git Server")) {
            ((!) row).activated();
            break;
        }
    }
    assert(asked == 1);
}

public void register_keep_safe_dialog_tests() {
    var prefix = "/app-views/keep-safe/";
    av_add_test(prefix + "everything", test_every_encrypted_project_is_kept_safe);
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
    av_add_test(prefix + "another-server", test_another_server_is_offered);
}

}
