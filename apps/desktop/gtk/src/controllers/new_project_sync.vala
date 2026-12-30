namespace HolderLinux {

// Puts each new project where Home already is, without asking. One that the server could read stays here, as only
// its owner can decide that. One that can't be sent yet is remembered and tried again.
public class NewProjectSync : Object {
    private const int64 AGAIN_US = 60 * TimeSpan.SECOND;

    private Settings? settings;
    private IHolderApi? api;
    private GuidedSetup setup;
    private Gee.ArrayList<string> waiting = new Gee.ArrayList<string>();
    // Those somebody has been told about, so that trying again doesn't repeat it.
    private Gee.HashSet<string> told = new Gee.HashSet<string>();
    private bool working = false;
    private bool more = false;
    private uint connection = 0;
    private int64 tried_at = 0;

    // problem is empty once its cards are there too; message says it to the person.
    public signal void ended(Project project, string message, string problem);

    public NewProjectSync(Settings? settings, uint retry_ms = SharedProjectSync.RETRY_MS) {
        this.settings = settings;
        setup = new GuidedSetup(retry_ms) { unattended = true };
        if (settings == null) return;
        foreach (var id in ((!) settings).get_strv(AppSettings.KEY_NEW_PROJECTS_WAITING)) {
            waiting.add(id);
            told.add(id);
        }
    }

    public void set_api_client(IHolderApi? api) {
        connection++;
        this.api = api;
        setup.set_api_client(api);
        if (api != null) try_waiting.begin();
    }

    // For those somebody chose to keep here after all.
    public void leave_out(Gee.Collection<string> ids) {
        foreach (var id in ids) {
            if (waiting.contains(id)) forget(id);
        }
    }

    // Whether Holder can make a repository beside Home's. Not where somebody made Home's by hand.
    public static bool can_follow(Project home) {
        return home.was_sent && ServerPlace.beside(home) != null;
    }

    public async void add(string project_id) {
        if (!waiting.contains(project_id)) waiting.add(project_id);
        remember();
        yield try_waiting();
    }

    // For when somebody comes back to Holder, which can be often.
    public async void try_again() {
        if (get_monotonic_time() - tried_at >= AGAIN_US) yield try_waiting();
    }

    private async void try_waiting() {
        more = true;
        if (working) return;
        working = true;
        var tried = new Gee.HashSet<string>();
        while (more && !waiting.is_empty) {
            more = false;
            var current = connection;
            yield try_each(tried, current);
            if (current != connection) tried.clear();
        }
        working = false;
    }

    private async void try_each(Gee.HashSet<string> tried, uint current) {
        tried_at = get_monotonic_time();
        // One that is made while this waits for an answer may not be in it.
        var ids = waiting.to_array();
        try {
            yield setup.load();
        } catch (Error e) {
            debug("new projects: %s", e.message);
            return;
        }
        if (current != connection || setup.home == null) return;
        var home = (!) setup.home;
        var stay = settings != null && ((!) settings).get_boolean(AppSettings.KEY_NEW_PROJECTS_STAY_HERE);
        var place = ServerPlace.beside(home);
        // Home comes first: they need it to be found again.
        if (!stay && place != null && !home.was_sent) return;
        foreach (var id in ids) {
            if (!waiting.contains(id)) continue;
            var item = stay || place == null ? null : still_to_do(id, (!) place);
            if (item == null) forget(id);
            else if (tried.add(id)) yield put_beside(home, (!) item, current);
            if (current != connection) return;
        }
    }

    private SafeProject? still_to_do(string id, ServerPlace place) {
        foreach (var item in setup.projects) {
            if (item.project.project_id != id || !item.encrypted) continue;
            // With an address, the daemon syncs it. One that Holder gave it may have no repository yet.
            return !item.connected || item.project.git_remote_url == place.address_for(item.project) ? item : null;
        }
        return null;
    }

    private async void put_beside(Project home, SafeProject item, uint current) {
        var place = (!) ServerPlace.beside(home);
        var where = SyncOverview.place_of(home);
        var on_github = where == "GitHub";
        var blocked = on_github ? yield not_the_account(place) : "";
        if (current != connection) return;
        var problem = blocked;
        if (blocked == "") {
            setup.place = on_github ? null : place;
            setup.only = item.project.project_id;
            yield setup.run();
            if (current != connection) return;
            problem = item.stage == SafeStage.SYNCED ? "" : item.problem != "" ? item.problem
                : "The server didn't make a repository for it.";
        }
        var name = item.project.name;
        if (item.stage == SafeStage.SYNCED || item.stage == SafeStage.SYNC_LATER) forget(item.project.project_id);
        if (problem == "") {
            ended(item.project, setup.home_problem == "" ? "“%s” now syncs with %s.".printf(name, where)
                : "“%s” now syncs with %s, but Home couldn't be sent. Holder will try again.".printf(name, where), "");
        } else if (told.add(item.project.project_id)) {
            ended(item.project, blocked != "" ? "“%s” is only on this device. %s".printf(name, blocked)
                : setup.needs_somebody || setup.refused ? "“%s” couldn't be sent to %s. See Preferences, under Sync.".printf(name, where)
                : "“%s” couldn't be sent to %s yet. Holder will try again.".printf(name, where), problem);
        }
    }

    // The daemon makes repositories in the account that is signed in, which has to be the one Home is in.
    private async string not_the_account(ServerPlace place) {
        var github = api as IGitHubSharingApi;
        var owner = place.folder.substring(int.max(place.folder.last_index_of_char(':'), place.folder.last_index_of_char('/')) + 1);
        if (github == null) return "";
        try {
            var account = yield ((!) github).get_github_account();
            if (account.signed_in && account.login.down() == owner.down()) return "";
            return "Home is in %s's GitHub account, which Holder isn't signed in to.".printf(owner);
        } catch (Error e) {
            // Setting it up runs into the same, and says so.
            debug("github account: %s", e.message);
            return "";
        }
    }

    private void forget(string id) {
        waiting.remove(id);
        told.remove(id);
        remember();
    }

    private void remember() {
        if (settings == null) return;
        // Not waiting.to_array(): it has no null at the end, which set_strv() reads up to.
        string[] ids = {};
        foreach (var id in waiting) ids += id;
        ((!) settings).set_strv(AppSettings.KEY_NEW_PROJECTS_WAITING, ids);
    }
}

}
