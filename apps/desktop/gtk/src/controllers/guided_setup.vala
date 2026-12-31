namespace HolderLinux {

public enum SafeStage { WAITING, MAKING, SYNCING, SYNCED, SYNC_LATER, FAILED }

// One project that is only on this device, and how far putting it on a server has come.
public class SafeProject : Object {
    public Project project { get; construct; }
    public bool included { get; set; }
    public SafeStage stage { get; internal set; default = SafeStage.WAITING; }
    public string problem { get; internal set; default = ""; }
    // The repository somebody made for it, when the server doesn't let Holder make one.
    public string address { get; set; default = ""; }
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

// Puts every chosen project on GitHub or another Git server, one after another. It belongs to the window, so it carries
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
    // Where they go, when it isn't GitHub.
    public ServerPlace? place { get; set; }
    // The server doesn't make repositories, so each project needs one that somebody made.
    public bool by_hand { get; set; default = false; }
    // The server wouldn't make the first one, so nothing has been put there.
    public bool refused { get; private set; default = false; }
    // What has to be put right on GitHub before the rest can go on.
    public GitHubSetupResult? needs { get; private set; }
    // Home's server has its list of the others as it is now, so its recovery file finds them all.
    public bool home_is_safe { get; private set; default = false; }
    // Why it isn't, once a run has ended.
    public string home_problem { get; private set; default = ""; }
    private uint loads = 0;

    // The only project to do, when it isn't all that were chosen.
    public string only { get; set; default = ""; }
    // Nobody is there to put things right on GitHub.
    public bool unattended { get; set; default = false; }
    // So trying again by itself won't help.
    public bool needs_somebody { get; private set; default = false; }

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
        refused = false;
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

    // Whether the server at place lets this device in: why not, or empty when it does.
    public async string try_place(ServerAccess access, ServerPlace place) throws Error {
        yield load();
        if (api == null || home == null) throw new IOError.FAILED("Holder isn't ready yet.");
        return yield access.check((!) api, place, (!) home);
    }

    // Does what is still to be done, so running it again tries what failed.
    public async void run() {
        if (running || api == null || (place == null && github == null)) return;
        var current = generation;
        running = true;
        home_is_safe = false;
        refused = false;
        needs_somebody = false;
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
            if (refused) {
                running = false;
                changed();
                return;
            }
        }
        var safe = yield sync_home(current);
        if (current != generation) return;
        home_is_safe = safe;
        running = false;
        changed();
    }

    public Gee.ArrayList<string> left_out() {
        var ids = new Gee.ArrayList<string>();
        foreach (var item in projects) {
            if (!chosen(item)) ids.add(item.project.project_id);
        }
        return ids;
    }

    public bool chosen(SafeProject item) {
        if (only != "" && item.project.project_id != only) return false;
        if (item.connected) return true;
        if (by_hand && item.address == "") return false;
        return item.included || item.always_included;
    }

    private async void keep_safe(SafeProject item, uint current) {
        // An address that was saved just before the server or the daemon went away may have no repository.
        var unsure = place != null && !by_hand && item.project.git_remote_url == ((!) place).address_for(item.project);
        if (!item.connected || unsure) {
            move(item, SafeStage.MAKING);
            var ready = place != null ? yield make_on_server(item, current) : yield make_on_github(item, current);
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
    private async bool make_on_github(SafeProject item, uint current) {
        try {
            var made = yield ((!) github).set_up_github_repository(item.project.project_id);
            if (current != generation) return false;
            if (made.outcome == "ready") return true;
            needs_somebody = unattended;
            var allowed = !unattended && yield wait_for_github(item, made, current);
            if (current != generation) return false;
            if (!allowed) move(item, SafeStage.FAILED, "GitHub isn't ready for it yet.");
            return allowed;
        } catch (Error e) {
            if (current == generation) move(item, SafeStage.FAILED, e.message);
            return false;
        }
    }

    // Servers that make repositories do it on the first push. What that push reports isn't to be
    // relied on: Forgejo's says it failed when it worked, so the server is asked again.
    private async bool make_on_server(SafeProject item, uint current) {
        var id = item.project.project_id;
        var address = by_hand ? item.address : ((!) place).address_for(item.project);
        var server = (!) api;
        try {
            var found = yield server.test_project_git_remote(id, address);
            if (current != generation) return false;
            var make = found.status == "not_found" && !by_hand;
            if (found.status != "reachable" && !make) {
                move(item, SafeStage.FAILED, KeepSafeText.not_connected(found.status, found.error_message));
                return false;
            }
            if (by_hand && found.remote_has_head) {
                move(item, SafeStage.FAILED, "That repository already has something in it. Make an empty one for this project.");
                return false;
            }
            yield server.set_project_git_remote(id, address);
            if (current != generation) return false;
            if (!make) return true;
        } catch (Error e) {
            if (current == generation) move(item, SafeStage.FAILED, e.message);
            return false;
        }
        string status;
        var problem = yield first_push(server, id, address, out status);
        if (current != generation) return false;
        if (problem == "") return true;
        // As far as Holder knows it has no server, so it mustn't look as if it had. If the repository was made after
        // all, trying again finds it.
        try {
            yield server.set_project_git_remote(id, null);
            item.connected = false;
        } catch (Error e) {
            debug("clear address: %s", e.message);
        }
        if (current != generation) return false;
        // Only this answer means that the server doesn't make them.
        refused = status == "not_found" && none_made();
        if (refused) move(item, SafeStage.WAITING);
        else move(item, SafeStage.FAILED, status == "not_found" ? "The server didn't make a repository for it." : problem);
        return false;
    }

    // Why there is no repository after it; empty when there is one.
    private static async string first_push(IHolderApi server, string project_id, string address, out string status) {
        status = "";
        try {
            var pushed = yield server.push_project_git(project_id);
            if (pushed.status == "pushed" || pushed.status == "up_to_date") return "";
        } catch (Error e) {
            debug("first push: %s", e.message);
        }
        try {
            var found = yield server.test_project_git_remote(project_id, address);
            status = found.status;
            return status == "reachable" ? "" : KeepSafeText.not_connected(status, found.error_message);
        } catch (Error e) {
            return e.message;
        }
    }

    private bool none_made() {
        foreach (var item in projects) {
            if (item.stage == SafeStage.SYNCED || item.stage == SafeStage.SYNC_LATER) return false;
        }
        return true;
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
                if (!ready && (now.outcome != ((!) needs).outcome || now.url != ((!) needs).url)) {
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
