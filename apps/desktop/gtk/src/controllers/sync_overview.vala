namespace HolderLinux {

// What someone should know about their cards' safety, most pressing first.
public enum SafetyGap { NONE, ONLY_HERE, NOT_SENT, NO_RECOVERY_FILE }

// How safe the projects on this device are: which are on a server, whether they sync, and whether
// Home's recovery file was saved. The window has one, for its own line and for Preferences.
public class SyncOverview : Object {
    private ListModel store;
    private Settings? settings;
    private IHolderApi? api;
    private Gee.ArrayList<Project> watched = new Gee.ArrayList<Project>();
    private Gee.HashSet<string> syncing = new Gee.HashSet<string>();
    // Used when there are no settings to keep them in.
    private string file_saved_for = "";
    private string dismissed = "";

    // While nothing was made here there's nothing to lose, and while a setup runs it says enough.
    private bool _quiet = true;
    public bool quiet {
        get { return _quiet; }
        set {
            if (_quiet == value) return;
            _quiet = value;
            changed();
        }
    }

    // How often what is on screen looks again.
    internal static uint look_again_ms = 30000;

    public signal void changed();
    // A sync that was asked for here has ended, and may have brought cards.
    public signal void synced(string project_id);

    public SyncOverview(ListModel store, Settings? settings) {
        this.store = store;
        this.settings = settings;
        store.items_changed.connect(watch_projects);
        watch_projects();
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        syncing.clear();
        changed();
    }

    // Home first, as the setup has them.
    public Gee.ArrayList<Project> projects() {
        var listed = new Gee.ArrayList<Project>();
        for (uint i = 0; i < store.get_n_items(); i++) {
            var project = (Project) store.get_item(i);
            if (project.is_home) listed.insert(0, project);
            else listed.add(project);
        }
        return listed;
    }

    public Project? home() {
        foreach (var project in watched) {
            if (project.is_home) return project;
        }
        return null;
    }

    public bool any_only_here() {
        foreach (var project in watched) {
            if (project.is_only_here) return true;
        }
        return false;
    }

    // Some have a server, but nothing was ever sent there from this device.
    public bool any_not_sent() {
        foreach (var project in watched) {
            if (!project.is_only_here && !project.was_sent) return true;
        }
        return false;
    }

    // Another Home, such as one brought from another device, has another file. So has one that moved to another
    // server, as the file says where to find it.
    public bool has_recovery_file {
        get {
            var id = settings != null ? ((!) settings).get_string(AppSettings.KEY_RECOVERY_FILE_SAVED_FOR) : file_saved_for;
            var current = home();
            return current != null && file_id((!) current) == id;
        }
    }

    private static string file_id(Project home) {
        return "%s %s".printf(home.project_id, home.git_remote_url ?? "");
    }

    public void note_recovery_file(Project home) {
        file_saved_for = file_id(home);
        if (settings != null) ((!) settings).set_string(AppSettings.KEY_RECOVERY_FILE_SAVED_FOR, file_saved_for);
        changed();
    }

    // New projects can go where Home is, which is what happens unless somebody says no.
    public bool offers_new_projects {
        get { return home() != null && NewProjectSync.can_follow((!) home()); }
    }

    public bool new_projects_stay_here {
        get { return settings != null && ((!) settings).get_boolean(AppSettings.KEY_NEW_PROJECTS_STAY_HERE); }
        set { if (settings != null) ((!) settings).set_boolean(AppSettings.KEY_NEW_PROJECTS_STAY_HERE, value); }
    }

    public SafetyGap gap() {
        var current = home();
        if (current == null) return SafetyGap.NONE;
        if (((!) current).is_only_here) return SafetyGap.ONLY_HERE;
        if (!((!) current).was_sent) return SafetyGap.NOT_SENT;
        return has_recovery_file ? SafetyGap.NONE : SafetyGap.NO_RECOVERY_FILE;
    }

    // What the main window mentions: a gap they haven't already been told about and put away.
    public SafetyGap gap_to_mention() {
        var found = gap();
        if (quiet || found == SafetyGap.NONE) return SafetyGap.NONE;
        var put_away = settings != null ? ((!) settings).get_string(AppSettings.KEY_SAFETY_LINE_DISMISSED) : dismissed;
        return put_away == name_of(found) ? SafetyGap.NONE : found;
    }

    public void dismiss() {
        dismissed = name_of(gap());
        if (settings != null) ((!) settings).set_string(AppSettings.KEY_SAFETY_LINE_DISMISSED, dismissed);
        changed();
    }

    private static string name_of(SafetyGap gap) {
        switch (gap) {
        case SafetyGap.ONLY_HERE: return "only-here";
        case SafetyGap.NOT_SENT: return "not-sent";
        case SafetyGap.NO_RECOVERY_FILE: return "no-recovery-file";
        default: return "";
        }
    }

    public string mention() {
        var found = gap();
        if (found == SafetyGap.NOT_SENT) {
            return "Home hasn't been sent to %s yet, so your cards aren't safe there.".printf(place_of((!) home()));
        }
        if (found == SafetyGap.NO_RECOVERY_FILE) {
            return "If you lose this device, you'll need a recovery file to open your synced cards.";
        }
        foreach (var project in watched) {
            if (project.was_sent) return "Some of your cards are only on this device.";
        }
        return "Your cards are only on this device.";
    }

    // Reads again how each project's syncing is going, as the daemon syncs by itself.
    public async void refresh() {
        var asked = api;
        var status = api as IProjectSyncStatusApi;
        if (status == null) return;
        foreach (var project in projects()) {
            if (project.is_only_here) continue;
            try {
                var now = yield ((!) status).get_project_sync_status(project.project_id);
                if (asked != api) return;
                project.sync = now;
            } catch (Error e) {
                debug("sync state of %s: %s", project.project_id, e.message);
            }
            if (asked != api) return;
        }
        changed();
    }

    public bool is_syncing(Project project) {
        return syncing.contains(project.project_id);
    }

    public async void sync_now(Project project) {
        if (api == null || project.is_only_here || !syncing.add(project.project_id)) return;
        var asked = api;
        changed();
        try {
            yield ((!) asked).sync_project_git(project.project_id);
        } catch (Error e) {
            // The daemon keeps why, and the refresh below reads it.
            debug("syncing %s: %s", project.project_id, e.message);
        }
        if (asked != api) return;
        syncing.remove(project.project_id);
        synced(project.project_id);
        yield refresh();
    }

    // Whether asking for a sync would do something that hasn't been done.
    public static bool is_behind(Project project) {
        var sync = project.sync;
        return !project.is_only_here && (!project.was_sent || push_failed(sync) || sync.last_sync_error.strip() != "" || sync.uncommitted_changes_count > 0 ||
                                         sync.unpushed_commits_count > 0);
    }

    // A fetch that works afterwards clears the error, but not this.
    private static bool push_failed(ProjectSyncState sync) {
        var status = sync.last_push_status.strip();
        return !(status in new string[] { "", "pushed", "up_to_date", "not_attempted" });
    }

    private static int64 last_synced(Project project) {
        var sync = project.sync;
        var pushed = sync.has_last_push_at ? sync.last_push_at : 0;
        var pulled = sync.has_last_pull_at ? sync.last_pull_at : 0;
        return int64.max(pushed, pulled);
    }

    public string describe(Project project, int64 now) {
        var where = place_of(project);
        var privacy = project.privacy_mode == "encrypted_git" ? "" : " · Not encrypted";
        if (project.is_only_here) return "Only on this device" + privacy;
        if (is_syncing(project)) return "Syncing with %s…".printf(where);
        var sync = project.sync;
        var problem = sync.last_sync_error.strip();
        if (problem != "") {
            var again = sync.has_next_retry_at || sync.has_next_pull_retry_at ? " Holder tries again by itself." : "";
            return "Couldn't sync with %s.%s\n%s".printf(where, again, problem);
        }
        if (push_failed(sync)) {
            return "Couldn't send to %s. Holder tries again by itself.%s".printf(where, privacy);
        }
        if (!project.was_sent) return "Nothing sent to %s from this device yet%s".printf(where, privacy);
        if (sync.uncommitted_changes_count > 0 || sync.unpushed_commits_count > 0) {
            return "Has changes that aren't on %s yet%s".printf(where, privacy);
        }
        return "Synced with %s %s%s".printf(where, TextUtils.format_relative_time(now, last_synced(project)), privacy);
    }

    // As people know it, or else its server's name.
    public static string place_of(Project project) {
        string host, port;
        var address = (project.git_remote_url ?? "").strip();
        if (!ServerIdentity.parse_address(address, out host, out port)) {
            try {
                host = Uri.parse(address, UriFlags.NONE).get_host() ?? "";
            } catch (UriError e) {
                host = "";
            }
        }
        switch (host.down()) {
        case "": return "its server";
        case "github.com": return "GitHub";
        case "gitlab.com": return "GitLab";
        default: return host;
        }
    }

    // Setting a server up or taking it away changes a project where it is.
    private void watch_projects() {
        foreach (var project in watched) project.notify["git-remote-url"].disconnect(server_changed);
        watched.clear();
        for (uint i = 0; i < store.get_n_items(); i++) {
            var project = (Project) store.get_item(i);
            project.notify["git-remote-url"].connect(server_changed);
            watched.add(project);
        }
        changed();
    }

    private void server_changed() {
        changed();
    }
}

}
