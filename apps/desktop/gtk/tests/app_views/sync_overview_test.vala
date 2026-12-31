using GLib;

namespace HolderLinuxTests {

private class SyncOverviewApi : FakeGitHubApi, HolderLinux.IProjectSyncStatusApi {
    public Gee.HashMap<string, HolderLinux.ProjectSyncState> states = new Gee.HashMap<string, HolderLinux.ProjectSyncState>();
    public Gee.ArrayList<string> asked = new Gee.ArrayList<string>();

    public async HolderLinux.ProjectSyncState get_project_sync_status(string project_id) throws Error {
        asked.add(project_id);
        if (!states.has_key(project_id)) throw new IOError.FAILED("no state");
        return states[project_id];
    }
}

private class SyncOverviewFixture : Object {
    public SyncOverviewApi api = new SyncOverviewApi();
    public GLib.ListStore store = new GLib.ListStore(typeof(HolderLinux.Project));
    public Settings? settings;
    public HolderLinux.Project home;
    public HolderLinux.Project garden;
    public HolderLinux.SyncOverview overview;

    public SyncOverviewFixture(bool with_settings = true) {
        settings = with_settings ? new Settings.with_backend(HolderLinux.AppSettings.SCHEMA_ID,
                                                             SettingsBackend.memory_settings_backend_new()) : null;
        if (settings != null) {
            ((!) settings).reset(HolderLinux.AppSettings.KEY_RECOVERY_FILE_SAVED_FOR);
            ((!) settings).reset(HolderLinux.AppSettings.KEY_SAFETY_LINE_DISMISSED);
            ((!) settings).reset(HolderLinux.AppSettings.KEY_NEW_PROJECTS_STAY_HERE);
            ((!) settings).reset(HolderLinux.AppSettings.KEY_NEW_PROJECTS_WAITING);
        }
        garden = new HolderLinux.Project("garden", "Garden & <Shed>", "encrypted_git", "/tmp/garden", 1, 1);
        home = new HolderLinux.Project("home", "Home", "encrypted_git", "/tmp/home", 1, 1) { is_home = true };
        store.append(garden);
        store.append(home);
        overview = new HolderLinux.SyncOverview(store, settings);
        overview.set_api_client(api);
        overview.quiet = false;
    }

    public void send(HolderLinux.Project project) {
        project.git_remote_url = "git@github.com:alice/%s.git".printf(project.project_id);
        api.states[project.project_id] = new HolderLinux.ProjectSyncState(null, 900);
        project.sync = api.states[project.project_id];
        overview.changed();
    }

    public string says(HolderLinux.Project project) {
        return overview.describe(project, 1000);
    }
}

private void test_the_line_says_what_is_missing() {
    foreach (var with_settings in new bool[] { true, false }) {
        var f = new SyncOverviewFixture(with_settings);
        var line = new HolderLinux.SafetyLine(f.overview);
        var set_up = 0;
        var file = 0;
        line.set_up_requested.connect(() => { set_up++; });
        line.recovery_file_requested.connect(() => { file++; });
        assert(line.visible && f.overview.mention() == "Your cards are only on this device.");
        line.act_btn.clicked();
        assert(set_up == 1 && file == 0);
        f.overview.quiet = true;
        assert(!line.visible);
        f.overview.quiet = false;
        // An address isn't a copy.
        f.garden.git_remote_url = "git@github.com:alice/garden.git";
        assert(f.overview.mention() == "Your cards are only on this device.");
        f.send(f.garden);
        assert(f.overview.mention() == "Some of your cards are only on this device.");

        // Put away, it stays away until there's something else to say.
        line.dismiss_btn.clicked();
        assert(!line.visible);
        // Having pulled from an empty repository isn't having sent anything.
        f.home.git_remote_url = "git@github.com:alice/home.git";
        f.home.sync = new HolderLinux.ProjectSyncState(null, null, 900);
        f.overview.changed();
        assert(line.visible && f.overview.mention().has_prefix("Home hasn't been sent to GitHub yet"));
        line.act_btn.clicked();
        assert(set_up == 2 && file == 0);
        f.send(f.home);
        assert(line.visible && line.act_btn.label == "Save Recovery File…");
        line.act_btn.clicked();
        assert(set_up == 2 && file == 1);
        f.overview.note_recovery_file(f.home);
        assert(!line.visible && f.overview.has_recovery_file);
        // The file says where Home is, so it's no use once Home has moved.
        f.home.git_remote_url = "git@gitlab.com:alice/home.git";
        assert(line.visible && !f.overview.has_recovery_file);
        f.home.git_remote_url = "git@github.com:alice/home.git";
        assert(!line.visible);

        // A Home from another device has another file.
        var other = new HolderLinux.Project("other", "Home", "encrypted_git", "/tmp/other", 1, 1, "git@github.com:alice/other.git");
        other.is_home = true;
        other.sync = new HolderLinux.ProjectSyncState(null, 900);
        f.store.splice(1, 1, { other });
        assert(line.visible && !f.overview.has_recovery_file);
        // One that has gone isn't listened to any more.
        f.store.remove_all();
        assert(!line.visible && f.overview.gap() == HolderLinux.SafetyGap.NONE);
    }
}

private void test_projects_say_how_their_syncing_goes() {
    var f = new SyncOverviewFixture();
    assert(f.says(f.garden) == "Only on this device" && !HolderLinux.SyncOverview.is_behind(f.garden));
    f.garden.git_remote_url = "git@github.com:alice/garden.git";
    assert(f.says(f.garden) == "Nothing sent to GitHub from this device yet" && HolderLinux.SyncOverview.is_behind(f.garden));
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 700, 880);
    assert(f.says(f.garden) == "Synced with GitHub 2m ago" && !HolderLinux.SyncOverview.is_behind(f.garden));
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 880, null, 0, 2);
    assert(f.says(f.garden) == "Has changes that aren't on GitHub yet" && HolderLinux.SyncOverview.is_behind(f.garden));
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 880, null, 0, 0, "", "", "No network.", 990, 1, 1200);
    assert(f.says(f.garden) == "Couldn't sync with GitHub. Holder tries again by itself.\nNo network.");
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 880, null, 0, 0, "", "", "It's gone.", 990);
    assert(f.says(f.garden) == "Couldn't sync with GitHub.\nIt's gone.");

    f.garden.sync = new HolderLinux.ProjectSyncState(null, null, 880);
    assert(f.says(f.garden) == "Nothing sent to GitHub from this device yet" && HolderLinux.SyncOverview.is_behind(f.garden));
    // The fetch that worked after it cleared the error.
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 700, 880, 0, 0, "auth_failed", "succeeded");
    assert(f.says(f.garden) == "Couldn't send to GitHub. Holder tries again by itself." &&
           HolderLinux.SyncOverview.is_behind(f.garden));

    var work = new HolderLinux.Project("work", "Work", "plain", "/tmp/work", 1, 1);
    assert(f.says(work) == "Only on this device · Not encrypted");
    string[,] places = {
        { "git@gitlab.com:alice/w.git", "GitLab" }, { "ssh://git@git.example.com:22/w.git", "git.example.com" },
        { "https://github.com/alice/w.git", "GitHub" }, { "/srv/w.git", "its server" }, { "http://[", "its server" }
    };
    for (var i = 0; i < places.length[0]; i++) {
        work.git_remote_url = places[i, 0];
        assert(HolderLinux.SyncOverview.place_of(work) == places[i, 1]);
    }
}

private Adw.ActionRow so_row(Gtk.Widget group, string title) {
    foreach (var widget in av_descendants(group)) {
        var row = widget as Adw.ActionRow;
        if (row != null && ((!) row).title == title) return (!) row;
    }
    Test.message("no row: %s", title);
    assert_not_reached();
}

private Gtk.Button so_sync_btn(Adw.ActionRow row) {
    foreach (var widget in av_descendants(row)) {
        if (widget is Gtk.Button && ((Gtk.Button) widget).label == "Sync Now") return (Gtk.Button) widget;
    }
    assert_not_reached();
}

private void test_preferences_list_every_project() {
    var f = new SyncOverviewFixture();
    f.api.shelf = f.overview.projects();
    f.garden.git_remote_url = "git@github.com:alice/garden.git";
    f.api.states["garden"] = new HolderLinux.ProjectSyncState(null, 880, null, 0, 1);
    var synced = new Gee.ArrayList<string>();
    f.overview.synced.connect((id) => { synced.add(id); });
    var group = new HolderLinux.ProjectSyncGroup(f.overview);
    var window = new Adw.Window() { content = group };
    window.present();
    var row = so_row(group, "Garden & <Shed>");
    assert(wait_for_condition(() => row.subtitle == "Has changes that aren't on GitHub yet", 5000));
    // Nothing is asked about one that has no server.
    assert(string.joinv(",", f.api.asked.to_array()) == "garden");
    assert(so_row(group, "Home").subtitle == "Only on this device" && !so_sync_btn(so_row(group, "Home")).visible);

    f.api.held = true;
    so_sync_btn(row).clicked();
    assert(row.subtitle == "Syncing with GitHub…" && !so_sync_btn(row).sensitive);
    f.api.states["garden"] = new HolderLinux.ProjectSyncState(null, new DateTime.now_utc().to_unix() - 120);
    f.api.held = false;
    assert(wait_for_condition(() => row.subtitle == "Synced with GitHub 2m ago", 5000));
    assert(!so_sync_btn(row).visible && synced.size == 1 && synced[0] == "garden");

    // A sync that fails is told by what the daemon kept about it.
    f.api.states["garden"] = new HolderLinux.ProjectSyncState(null, 880, null, 0, 0, "", "", "No network.", 990);
    f.api.fail_sync_project_git = true;
    f.overview.sync_now.begin(f.garden);
    assert(wait_for_condition(() => row.subtitle.has_suffix("No network."), 5000));

    f.store.remove(0);
    assert(so_row(group, "Home").visible);
    f.store.remove_all();
    // With no projects here, it still leads to those that are elsewhere.
    assert(group.visible && av_find_label(group, "Home") == null && group.missing_btn.get_mapped());
    window.destroy();
}

private void test_preferences_say_what_is_missing() {
    var f = new SyncOverviewFixture();
    var group = new HolderLinux.KeepSafeGroup(f.overview);
    so_row(group, "Only on this device");
    so_row(group, "No recovery file saved yet");
    assert(group.set_up_btn.label == "Set Up…" && group.set_up_btn.has_css_class("suggested-action"));
    f.send(f.home);
    so_row(group, "Some projects are only on this device");
    assert(group.set_up_btn.label == "Add Projects…" && !group.set_up_btn.has_css_class("suggested-action"));
    assert(group.save_file_btn.has_css_class("suggested-action"));
    f.garden.git_remote_url = "git@github.com:alice/garden.git";
    f.overview.note_recovery_file(f.home);
    so_row(group, "Some projects haven't been sent yet");
    assert(!group.set_up_btn.visible);
    f.send(f.garden);
    so_row(group, "Every project has a copy on a server");
    so_row(group, "Recovery file saved");
    assert(!group.set_up_btn.visible && group.save_file_btn.label == "Save Again…");
    assert(!group.save_file_btn.has_css_class("suggested-action"));
}

private void test_what_is_shown_looks_again() {
    var usual = HolderLinux.SyncOverview.look_again_ms;
    HolderLinux.SyncOverview.look_again_ms = 20;
    var f = new SyncOverviewFixture();
    f.home.git_remote_url = "git@github.com:alice/home.git";
    var line = new HolderLinux.SafetyLine(f.overview);
    var window = new Adw.Window() { content = line };
    window.present();
    assert(line.visible);
    // The daemon sends it by itself.
    f.api.states["home"] = new HolderLinux.ProjectSyncState(null, 900);
    assert(wait_for_condition(() => f.overview.gap() == HolderLinux.SafetyGap.NO_RECOVERY_FILE, 5000));
    f.overview.note_recovery_file(f.home);
    // Nothing is asked once there's nothing to say.
    assert(!line.visible);
    av_settle();
    var asked = f.api.asked.size;
    var waited = false;
    Timeout.add(100, () => { waited = true; return Source.REMOVE; });
    assert(wait_for_condition(() => waited, 5000) && f.api.asked.size == asked);
    window.destroy();
    HolderLinux.SyncOverview.look_again_ms = usual;
}

private string so_add_new(HolderLinux.NewProjectSync sync, SyncOverviewFixture f, string id) {
    var said = "nothing";
    var handler = sync.ended.connect((project, message, problem) => { said = message; });
    var done = false;
    f.api.calls.clear();
    sync.add.begin(id, () => { done = true; });
    assert(wait_for_condition(() => done, 5000));
    sync.disconnect(handler);
    return said;
}

private int so_waiting(SyncOverviewFixture f) {
    return ((!) f.settings).get_strv(HolderLinux.AppSettings.KEY_NEW_PROJECTS_WAITING).length;
}

private void test_new_projects_go_where_home_is() {
    var f = new SyncOverviewFixture();
    f.api.shelf = f.overview.projects();
    var fresh = new HolderLinux.Project("fresh", "Fresh", "encrypted_git", "/tmp/fresh", 1, 1);
    var open_one = new HolderLinux.Project("open", "Open", "plain", "/tmp/open", 1, 1);
    ((!) f.api.shelf).add(fresh);
    ((!) f.api.shelf).add(open_one);
    var sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    var group = new HolderLinux.KeepSafeGroup(f.overview);

    // Home isn't anywhere yet.
    assert(so_add_new(sync, f, "fresh") == "nothing" && fresh.is_only_here && !group.stay_row.visible);
    // Somebody put it there by hand, perhaps in an account Holder doesn't know.
    f.send(f.home);
    assert(!group.stay_row.visible && so_add_new(sync, f, "fresh") == "nothing" && f.api.calls.is_empty);
    f.home.git_remote_url = "git@github.com:Alice/holder-home-home.git";
    f.overview.changed();
    assert(group.stay_row.visible && "GitHub" in group.stay_row.subtitle);
    assert(so_add_new(sync, f, "open") == "nothing" && open_one.is_only_here);
    group.stay_row.active = true;
    assert(so_add_new(sync, f, "fresh") == "nothing" && fresh.is_only_here && so_waiting(f) == 0);
    group.stay_row.active = false;

    // It never goes to another account than Home's, and says so once.
    f.api.login = "alice-at-work";
    assert(so_add_new(sync, f, "fresh") == "“Fresh” is only on this device. Home is in Alice's GitHub account, " +
        "which Holder isn't signed in to.");
    assert(so_add_new(sync, f, "fresh") == "nothing" && f.api.calls.is_empty && fresh.is_only_here);
    f.api.login = "alice";

    // Nobody is asked to do something on GitHub.
    f.api.setup = new HolderLinux.GitHubSetupResult("install", "", "https://github.com/apps/holder");
    sync = new HolderLinux.NewProjectSync(null, 1);
    sync.set_api_client(f.api);
    assert(so_add_new(sync, f, "fresh") == "“Fresh” couldn't be sent to GitHub. See Preferences, under Sync.");
    assert(fresh.is_only_here);
    f.api.setup = new HolderLinux.GitHubSetupResult("ready", "alice/fresh");
    f.api.wont_sync.add("home");
    assert(so_add_new(sync, f, "fresh") == "“Fresh” now syncs with GitHub, but Home couldn't be sent. Holder will try again.");
    assert(fresh.was_sent);
    // Home has to know where the new one is. Those that were left out stay out.
    assert(string.joinv(", ", f.api.calls.to_array()).has_prefix("set up fresh, sync fresh, sync home"));
    assert(f.garden.is_only_here);
}

private void test_new_projects_follow_home_to_other_servers() {
    var f = new SyncOverviewFixture();
    f.api.shelf = f.overview.projects();
    var server = f.api.server = new PretendGitServer();
    var sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    f.home.sync = new HolderLinux.ProjectSyncState(null, 900);
    // Somebody made Home's repository, so Holder doesn't know how to make another.
    f.home.git_remote_url = "git@git.example.com:alice/mine.git";
    assert(!f.overview.offers_new_projects && so_add_new(sync, f, "garden") == "nothing");
    // The name Home had when its repository was made.
    f.home.git_remote_url = "git@git.example.com:alice/holder-my-things-home.git";
    assert(f.overview.offers_new_projects);
    server.makes_repositories = false;
    assert(so_add_new(sync, f, "garden") == "“Garden & <Shed>” couldn't be sent to git.example.com. See Preferences, under Sync.");
    assert(f.garden.is_only_here);
    server.makes_repositories = true;
    assert(so_add_new(sync, f, "garden") == "“Garden & <Shed>” now syncs with git.example.com.");
    assert(f.garden.git_remote_url == "git@git.example.com:alice/holder-garden-shed-garden.git");
}

private void test_a_project_made_offline_goes_later() {
    var f = new SyncOverviewFixture();
    f.api.shelf = f.overview.projects();
    var shed = new HolderLinux.Project("shed", "Shed", "encrypted_git", "/tmp/shed", 1, 1);
    ((!) f.api.shelf).add(shed);
    var server = f.api.server = new PretendGitServer();
    f.home.sync = new HolderLinux.ProjectSyncState(null, 900);
    f.home.git_remote_url = "git@git.example.com:alice/holder-home-home.git";
    var sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    server.trouble = "unreachable";
    assert(so_add_new(sync, f, "garden") == "“Garden & <Shed>” couldn't be sent to git.example.com yet. Holder will try again.");
    assert(f.garden.is_only_here && so_waiting(f) == 1);
    // It was tried just now, so coming back to Holder doesn't try it yet.
    f.api.calls.clear();
    sync.try_again.begin();
    av_settle();
    assert(f.api.calls.is_empty);

    // Still offline when Holder starts again: nobody has to hear it twice.
    var said = new Gee.ArrayList<string>();
    sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.ended.connect((project, message, problem) => { said.add(message); });
    sync.set_api_client(f.api);
    assert(wait_for_condition(() => f.api.calls.contains("test garden"), 5000));
    av_settle();
    assert(said.is_empty && so_waiting(f) == 1);

    // Making another tries both.
    server.trouble = "";
    f.api.calls.clear();
    sync.add.begin("shed");
    assert(wait_for_condition(() => said.size == 2, 5000));
    assert(said[0] == "“Garden & <Shed>” now syncs with git.example.com." && said[1] == "“Shed” now syncs with git.example.com.");
    assert(f.garden.was_sent && shed.was_sent && so_waiting(f) == 0);

    // However many there are, and in the order they were made.
    f.home.sync = new HolderLinux.ProjectSyncState();
    sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    var expected = "";
    for (var i = 1; i <= 9; i++) {
        var id = "new-%d".printf(i);
        ((!) f.api.shelf).add(new HolderLinux.Project(id, id, "encrypted_git", "/tmp/" + id, 1, 1));
        // Home has a server, but hasn't been sent there yet, so they wait for it.
        assert(so_add_new(sync, f, id) == "nothing" && f.api.calls.is_empty);
        expected += id + " ";
        assert(string.joinv(" ", ((!) f.settings).get_strv(HolderLinux.AppSettings.KEY_NEW_PROJECTS_WAITING)) + " " == expected);
    }
    // Unticked in the setup, they stay here.
    var setup = new HolderLinux.GuidedSetup(1);
    setup.set_api_client(f.api);
    setup.load.begin();
    assert(wait_for_condition(() => setup.projects.size == 10, 5000));
    foreach (var item in setup.projects) item.included = item.project.project_id == "new-1";
    sync.leave_out(setup.left_out());
    assert(so_waiting(f) == 1);
    f.home.sync = new HolderLinux.ProjectSyncState(null, 900);
    sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    assert(wait_for_condition(() => so_waiting(f) == 0, 5000));
    foreach (var project in (!) f.api.shelf) {
        if (project.project_id.has_prefix("new-")) assert(project.is_only_here == (project.project_id != "new-1"));
    }

    // One that is gone by then is forgotten.
    ((!) f.settings).set_strv(HolderLinux.AppSettings.KEY_NEW_PROJECTS_WAITING, { "deleted" });
    sync = new HolderLinux.NewProjectSync(f.settings, 1);
    sync.set_api_client(f.api);
    assert(wait_for_condition(() => so_waiting(f) == 0, 5000));
}

private class FakeHomeDevicesApi : Object, HolderLinux.IHomeDevicesApi {
    public Gee.ArrayList<HolderLinux.HomeDevice> devices = new Gee.ArrayList<HolderLinux.HomeDevice>();
    public Gee.ArrayList<string> calls = new Gee.ArrayList<string>();
    public string? failure = null;
    private HolderLinux.HomeDevice? taken_off = null;

    public FakeHomeDevicesApi() {
        devices.add(new HolderLinux.HomeDevice("d1", "alice-laptop", 1, true, "", true));
    }

    public async Gee.ArrayList<HolderLinux.HomeDevice> list_home_devices() throws Error {
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        return copy();
    }

    public async Gee.ArrayList<HolderLinux.HomeDevice> remove_home_device(string device_id) throws Error {
        calls.add("remove " + device_id);
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        foreach (var device in copy()) {
            if (device.device_id != device_id) continue;
            taken_off = device;
            devices.remove(device);
        }
        return copy();
    }

    public async Gee.ArrayList<HolderLinux.HomeDevice> restore_home_device(string device_id) throws Error {
        calls.add("restore " + device_id);
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        devices.add((!) taken_off);
        return copy();
    }

    private Gee.ArrayList<HolderLinux.HomeDevice> copy() {
        var result = new Gee.ArrayList<HolderLinux.HomeDevice>();
        result.add_all(devices);
        return result;
    }
}

private void test_devices_can_be_taken_off_the_list() {
    var f = new SyncOverviewFixture();
    var api = new FakeHomeDevicesApi();
    // One device alone is no news.
    var group = new HolderLinux.DevicesGroup(api, f.overview, false);
    av_settle();
    assert(av_find_label(group, "alice-laptop") == null);
    // Without this one, another alone shows that it's missing.
    var this_one = api.devices.remove_at(0);
    api.devices.add(new HolderLinux.HomeDevice("d9", "alice-desktop", 1));
    f.overview.changed();
    av_settle();
    assert(av_find_label(group, "alice-desktop") != null);
    api.devices.clear();
    api.devices.add(this_one);
    api.devices.add(new HolderLinux.HomeDevice("d2", "Pixel <3", 1798700000, true, "SHA256:abc"));
    api.devices.add(new HolderLinux.HomeDevice("d3", " ", 1798700001, false));
    f.overview.changed();
    av_settle();
    foreach (var text in new string[] { "alice-laptop", "This device", "Pixel <3", "A device without a name",
                                        "Didn't finish joining, but may be able to open your Home" }) {
        assert(av_find_label(group, text) != null);
    }
    assert(av_find_label(group, HolderLinux.AddDeviceText.ROW) == null);
    assert(HolderLinux.DevicesText.about(api.devices[1]).has_prefix("Added "));

    // What locks one out depends on where the projects are.
    f.send(f.home);
    f.garden.git_remote_url = "ssh://git@git.example.com/alice/garden.git";
    f.garden.sync = new HolderLinux.ProjectSyncState(null, 900);
    var how = HolderLinux.DevicesText.how_to_remove(api.devices[1], f.overview.projects());
    assert(how.contains("doesn't lock it out") && how.contains("On GitHub, take away Holder's access"));
    assert(how.contains("SSH key there, delete it as well"));
    assert(how.contains("On git.example.com, delete its key (below) from your account."));
    assert(HolderLinux.DevicesText.how_to_remove(api.devices[2], f.overview.projects()).contains("delete the key it uses"));

    assert(how.has_suffix("any other server that the lost device's projects use."));
    var nowhere = new Gee.ArrayList<HolderLinux.Project>();
    assert(HolderLinux.DevicesText.how_to_remove(api.devices[1], nowhere).has_suffix("doesn't lock it out."));

    var toasts = new Gee.ArrayList<Adw.Toast>();
    group.said.connect((toast) => { toasts.add(toast); });
    var window = new Adw.Window() { content = group };
    window.present();
    av_settle();
    // Only the others have a button: the second is this one's neighbour.
    foreach (var response in new string[] { "cancel", "remove" }) {
        av_button_with_label(group, "Remove…").clicked();
        assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
        var asking = (Adw.AlertDialog) (!) window.get_visible_dialog();
        assert(asking.heading == "Remove “Pixel <3”?" && av_find_label(asking, "SHA256:abc") != null);
        assert(av_find_label(asking, "Holder's Access on GitHub") != null);
        assert(av_find_label(asking, "SSH Keys on GitHub") != null);
        wait_for_dialog_open_frames(asking);
        av_answer(asking, response);
        assert(wait_for_condition(() => window.get_visible_dialog() == null));
    }
    assert(wait_for_condition(() => toasts.size == 1));
    assert(api.calls.size == 1 && api.calls[0] == "remove d2");
    assert(av_find_label(group, "Pixel <3") == null);
    assert(toasts[0].title == "“Pixel <3” is off the list." && toasts[0].button_label == "Undo");

    toasts[0].button_clicked();
    assert(wait_for_condition(() => av_find_label(group, "Pixel <3") != null));

    // One that can't be removed stays, and so does the list when it can't be read.
    api.failure = "Home is locked";
    f.overview.changed();
    av_settle();
    av_button_with_label(group, "Remove…").clicked();
    assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
    wait_for_dialog_open_frames((!) window.get_visible_dialog());
    av_answer((Adw.AlertDialog) (!) window.get_visible_dialog(), "remove");
    assert(wait_for_condition(() => toasts.size == 2));
    assert(toasts[1].title.has_prefix("Couldn't remove it: ") && toasts[1].title.contains("Home is locked"));
    assert(av_find_label(group, "alice-laptop") != null);
    window.destroy();
}

private void test_sync_groups_are_freed() {
    var f = new SyncOverviewFixture();
    lt_check("SafetyLine", new HolderLinux.SafetyLine(f.overview));
    lt_check("KeepSafeGroup", new HolderLinux.KeepSafeGroup(f.overview));
    lt_check("DevicesGroup", new HolderLinux.DevicesGroup(new FakeHomeDevicesApi(), f.overview, true));
    lt_check("ProjectSyncGroup", new HolderLinux.ProjectSyncGroup(f.overview));
}

private void test_preferences_lead_to_a_projects_settings() {
    var f = new SyncOverviewFixture();
    var group = new HolderLinux.ProjectSyncGroup(f.overview);
    var asked = "";
    group.settings_requested.connect((project_id) => { asked = project_id; });
    av_button_with_label(so_row(group, "Garden & <Shed>"), "Settings…").clicked();
    assert(asked == "garden");
}

private void test_preferences_say_which_projects_arent_here() {
    var f = new SyncOverviewFixture();
    var group = new HolderLinux.ProjectSyncGroup(f.overview);
    var row = (Adw.ActionRow) (!) group.missing_btn.get_ancestor(typeof(Adw.ActionRow));
    // The list may never come, and Show… is how to find out why.
    assert(row.visible && row.title == "Projects not on this device" && row.subtitle == "");
    var missing = new Gee.ArrayList<HolderLinux.MissingProject>();
    // Without any it's still the way to look.
    group.show_missing(missing);
    assert(row.visible && row.title == "Projects not on this device" && row.subtitle == "None: all your projects are here");
    missing.add(new HolderLinux.MissingProject("p7", "Recipes & <More>", "never_synced"));
    group.show_missing(missing);
    assert(row.title == "1 project isn't on this device" && row.subtitle == "Recipes & <More>");
    missing.add(new HolderLinux.MissingProject("p8", "Old Diary", "removed_here"));
    group.show_missing(missing);
    assert(row.title == "2 projects aren't on this device" && row.subtitle == "Recipes & <More>, Old Diary");
    var asked = 0;
    group.missing_requested.connect(() => { asked++; });
    group.missing_btn.clicked();
    assert(asked == 1);
    // It stays last.
    f.store.append(new HolderLinux.Project("new", "Newest", "encrypted_git", "/tmp/new", 1, 1));
    assert(so_row(group, "Newest").get_next_sibling() == row);
}

private void test_the_phone_is_offered_once_it_is_switched_on() {
    var f = new SyncOverviewFixture();
    var off = new HolderLinux.DevicesGroup(null, f.overview, false);
    assert(off.phone_btn.get_ancestor(typeof(Adw.ActionRow)) == null);
    var on = new HolderLinux.DevicesGroup(null, f.overview, true);
    assert(on.phone_btn.get_ancestor(typeof(Adw.ActionRow)) != null);
    var asked = "";
    on.phone_requested.connect(() => { asked += "phone "; });
    on.import_requested.connect(() => { asked += "import"; });
    on.phone_btn.clicked();
    on.import_btn.clicked();
    assert(asked == "phone import");
}

public void register_sync_overview_tests() {
    var prefix = "/app-views/keep-safe/overview/";
    av_add_test(prefix + "line", test_the_line_says_what_is_missing);
    av_add_test(prefix + "words", test_projects_say_how_their_syncing_goes);
    av_add_test(prefix + "projects", test_preferences_list_every_project);
    av_add_test(prefix + "groups", test_preferences_say_what_is_missing);
    av_add_test(prefix + "new-projects", test_new_projects_go_where_home_is);
    av_add_test(prefix + "new-projects-elsewhere", test_new_projects_follow_home_to_other_servers);
    av_add_test(prefix + "new-projects-offline", test_a_project_made_offline_goes_later);
    av_add_test(prefix + "looks-again", test_what_is_shown_looks_again);
    av_add_test(prefix + "device-list", test_devices_can_be_taken_off_the_list);
    av_add_test(prefix + "freed", test_sync_groups_are_freed);
    av_add_test(prefix + "settings", test_preferences_lead_to_a_projects_settings);
    av_add_test(prefix + "missing", test_preferences_say_which_projects_arent_here);
    av_add_test(prefix + "devices", test_the_phone_is_offered_once_it_is_switched_on);
}

}
