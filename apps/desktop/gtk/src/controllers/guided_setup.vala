namespace HolderLinux {

public enum SafeStage { WAITING, MAKING, SYNCING, SYNCED, SYNC_LATER, FAILED }

// One project that is only on this device, and how far putting it on a server has come.
public class SafeProject : Object {
    public Project project { get; construct; }
    public bool included { get; set; }
    public SafeStage stage { get; internal set; default = SafeStage.WAITING; }
    public string problem { get; internal set; default = ""; }
    // It has a server, whether or not anything was sent there.
    public bool connected { get; internal set; }

    public bool encrypted { get { return project.privacy_mode == "encrypted_git"; } }
    // Home has the keys to the others, so they can't be brought back without it.
    public bool always_included { get { return project.is_home && encrypted; } }

    public SafeProject(Project project) {
        Object(project: project);
        connected = !project.is_only_here;
        included = encrypted || connected;
    }
}

// Puts every chosen project on GitHub, one after another. It belongs to the window, so it carries
// on when its dialog is closed.
public class GuidedSetup : Object {
    private const int SETUP_POLLS = 200;

    private IHolderApi? api;
    private IGitHubSharingApi? github;
    private uint retry_ms;
    private uint setup_poll_ms;
    private uint generation = 0;
    private bool page_opened = false;
    private bool skipping = false;

    // Those that no server has a copy of, Home first. Some may have an address already.
    public Gee.ArrayList<SafeProject> projects { get; private set; default = new Gee.ArrayList<SafeProject>(); }
    public Gee.ArrayList<Project> synced_before { get; private set; default = new Gee.ArrayList<Project>(); }
    public Project? home { get; private set; }
    public bool running { get; private set; default = false; }
    // What has to be put right on GitHub before the rest can go on.
    public GitHubSetupResult? needs { get; private set; }
    // Home's server has its list of the others as it is now, so its recovery file finds them all.
    public bool home_is_safe { get; private set; default = false; }
    // Why it isn't, once a run has ended.
    public string home_problem { get; private set; default = ""; }
    private uint loads = 0;

    public bool available { get { return github != null; } }

    public signal void changed();
    // The project has a server now, whether or not its first sync worked.
    public signal void project_connected(string project_id);

    public GuidedSetup(uint retry_ms = SharedProjectSync.RETRY_MS, uint setup_poll_ms = 3000) {
        this.retry_ms = retry_ms;
        this.setup_poll_ms = setup_poll_ms;
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        github = api as IGitHubSharingApi;
        generation++;
        foreach (var item in projects) {
            if (item.stage == SafeStage.MAKING || item.stage == SafeStage.SYNCING || (running && item.stage == SafeStage.WAITING)) {
                item.stage = SafeStage.FAILED;
                item.problem = "Holder was interrupted. Close this and open it again to go on.";
            }
        }
        projects.clear();
        synced_before.clear();
        home = null;
        running = false;
        needs = null;
        home_is_safe = false;
        changed();
    }

    public async void load() throws Error {
        if (running || api == null) return;
        var current = generation;
        var ticket = ++loads;
        var listed = yield ((!) api).list_projects();
        if (current != generation || ticket != loads || running) return;
        projects.clear();
        synced_before.clear();
        home = null;
        home_is_safe = false;
        foreach (var project in listed) {
            if (project.is_home) home = project;
            if (project.was_sent) synced_before.add(project);
            else if (project.is_home) projects.insert(0, new SafeProject(project));
            else projects.add(new SafeProject(project));
        }
        changed();
    }

    // Does what is still to be done, so running it again tries what failed.
    public async void run() {
        if (running || api == null || github == null) return;
        var current = generation;
        running = true;
        home_is_safe = false;
        home_problem = "";
        foreach (var item in projects) {
            if (chosen(item) && (item.stage == SafeStage.FAILED || item.stage == SafeStage.SYNC_LATER))
                item.stage = SafeStage.WAITING;
        }
        changed();
        foreach (var item in projects.to_array()) {
            if (!chosen(item) || item.stage != SafeStage.WAITING) continue;
            yield keep_safe(item, current);
            if (current != generation) return;
        }
        var safe = yield sync_home(current);
        if (current != generation) return;
        home_is_safe = safe;
        running = false;
        changed();
    }

    private static bool chosen(SafeProject item) {
        return item.included || item.always_included;
    }

    private async void keep_safe(SafeProject item, uint current) {
        if (!item.connected) {
            var ready = yield make_repository(item, current);
            if (current != generation || !ready) return;
            item.connected = true;
            project_connected(item.project.project_id);
        }
        move(item, SafeStage.SYNCING);
        var problem = yield SharedProjectSync.run((!) api, item.project.project_id, true, retry_ms);
        if (current != generation) return;
        move(item, problem == "" ? SafeStage.SYNCED : SafeStage.SYNC_LATER, problem);
    }

    // True once the project has one; otherwise it has said why not.
    private async bool make_repository(SafeProject item, uint current) {
        move(item, SafeStage.MAKING);
        try {
            var made = yield ((!) github).set_up_github_repository(item.project.project_id);
            if (current != generation) return false;
            if (made.outcome == "ready") return true;
            var allowed = yield wait_for_github(item, made, current);
            if (current != generation) return false;
            if (!allowed) move(item, SafeStage.FAILED, "GitHub isn't ready for it yet.");
            return allowed;
        } catch (Error e) {
            if (current == generation) move(item, SafeStage.FAILED, e.message);
            return false;
        }
    }

    private void move(SafeProject item, SafeStage stage, string problem = "") {
        item.stage = stage;
        item.problem = problem;
        changed();
    }

    // Until they've done what GitHub asks; false when they skip it, or it takes too long.
    private async bool wait_for_github(SafeProject item, GitHubSetupResult first, uint current) {
        needs = first;
        page_opened = false;
        skipping = false;
        changed();
        var ready = false;
        var polls = 0;
        while (!ready && !skipping && polls < SETUP_POLLS) {
            yield wait(setup_poll_ms);
            if (current != generation) return false;
            if (!page_opened || skipping) continue;
            polls++;
            try {
                var now = yield ((!) github).set_up_github_repository(item.project.project_id);
                if (current != generation) return false;
                ready = now.outcome == "ready";
                if (!ready && now.url != ((!) needs).url) {
                    needs = now;
                    changed();
                }
            } catch (Error e) {
                if (current != generation) return false;
                continue; // a check that failed says nothing about what they did
            }
        }
        needs = null;
        changed();
        return ready;
    }

    // Opens the page where GitHub's question is answered, then notices the answer by itself.
    public void open_github(IUriLauncher launcher) throws Error {
        if (needs == null || !((!) needs).url.has_prefix("https://github.com/")) return;
        page_opened = true;
        launcher.launch(((!) needs).url);
    }

    public void skip() {
        skipping = needs != null;
    }

    // Nobody is there to answer GitHub's question once the dialog is closed.
    public void stop_waiting() {
        if (needs == null) return;
        generation++;
        needs = null;
        running = false;
        foreach (var item in projects) {
            if (item.stage == SafeStage.MAKING) item.stage = SafeStage.WAITING;
        }
        changed();
    }

    // Home lists the others with their addresses, which they have only just been given.
    private async bool sync_home(uint current) {
        if (home == null) return false;
        var id = ((!) home).project_id;
        foreach (var item in projects) {
            if (item.project.project_id == id && item.stage != SafeStage.SYNCED && item.stage != SafeStage.SYNC_LATER)
                return false;
        }
        var problem = yield SharedProjectSync.run((!) api, id, true, retry_ms);
        if (current != generation) return false;
        home_problem = problem;
        foreach (var item in projects) {
            if (item.project.project_id == id) move(item, problem == "" ? SafeStage.SYNCED : SafeStage.SYNC_LATER, problem);
        }
        return problem == "";
    }

    private async void wait(uint ms) {
        Timeout.add(ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }
}

}
