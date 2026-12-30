namespace HolderLinux {

// Puts each new project where Home already is, without asking. One that the server could read stays here, as only
// its owner can decide that.
public class NewProjectSync : Object {
    private Settings? settings;
    private GuidedSetup setup;
    private Gee.ArrayList<string> waiting = new Gee.ArrayList<string>();
    private bool working = false;
    private uint connection = 0;

    // problem is empty once its cards are there too.
    public signal void ended(Project project, string where, string problem);

    public NewProjectSync(Settings? settings, uint retry_ms = SharedProjectSync.RETRY_MS) {
        this.settings = settings;
        setup = new GuidedSetup(retry_ms) { unattended = true };
    }

    public void set_api_client(IHolderApi? api) {
        connection++;
        waiting.clear();
        setup.set_api_client(api);
    }

    // Whether Holder can make a repository beside Home's. Not where somebody made Home's by hand.
    public static bool can_follow(Project home) {
        return home.was_sent && (SyncOverview.place_of(home) == "GitHub" || ServerPlace.beside(home) != null);
    }

    public async void add(string project_id) {
        waiting.add(project_id);
        if (working) return;
        working = true;
        while (!waiting.is_empty) {
            yield put_beside_home(waiting.remove_at(0));
        }
        working = false;
    }

    private async void put_beside_home(string project_id) {
        if (settings != null && ((!) settings).get_boolean(AppSettings.KEY_NEW_PROJECTS_STAY_HERE)) return;
        var current = connection;
        try {
            yield setup.load();
        } catch (Error e) {
            debug("new project %s: %s", project_id, e.message);
            return;
        }
        if (current != connection || setup.home == null || !can_follow((!) setup.home)) return;
        SafeProject? found = null;
        foreach (var item in setup.projects) {
            if (item.project.project_id == project_id) found = item;
        }
        if (found == null || !((!) found).encrypted || ((!) found).connected) return;
        var item = (!) found;
        var where = SyncOverview.place_of((!) setup.home);
        setup.place = where == "GitHub" ? null : ServerPlace.beside((!) setup.home);
        setup.only = project_id;
        yield setup.run();
        if (current != connection) return;
        var problem = item.stage == SafeStage.SYNCED ? "" : item.problem != "" ? item.problem : "The server didn't make a repository for it.";
        ended(item.project, where, problem);
    }
}

}
