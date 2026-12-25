namespace HolderLinux {

// Keeps the owner told about devices asking to join their projects, whichever tool is open. The
// daemon asks GitHub now and then; this only reads what it last found.
public class DeviceRequestNotices : Object {
    public const uint CHECK_MS = 60 * 1000;

    private IScheduler scheduler;
    private IGitHubSharingApi? github;
    private Gee.ArrayList<GitHubDeviceRequest> pending = new Gee.ArrayList<GitHubDeviceRequest>();
    private Gee.HashSet<string> told = new Gee.HashSet<string>();
    private Gee.HashSet<string> known_removals = new Gee.HashSet<string>();
    private bool read_once = false;
    private uint timer = 0;
    private bool checking = false;
    private uint generation = 0;

    // Requests nobody has been told about yet.
    public signal void arrived(Gee.ArrayList<GitHubDeviceRequest> requests);
    public signal void changed();
    // A device was removed while the app was open. Earlier ones are listed in Contributors.
    public signal void removed(GitHubRemovedDevice device);

    public DeviceRequestNotices(IScheduler? scheduler = null) {
        this.scheduler = scheduler ?? new MainLoopScheduler();
    }

    ~DeviceRequestNotices() {
        stop();
    }

    public void set_api_client(IHolderApi? api) {
        stop();
        generation++;
        checking = false;
        read_once = false;
        github = api as IGitHubSharingApi;
        if (github != null) {
            timer = start(scheduler, this);
            check.begin();
        } else if (pending.size > 0) {
            pending.clear();
            changed();
        }
    }

    public async void check() {
        if (checking || github == null) return;
        var current = generation;
        checking = true;
        GitHubDeviceRequests? found = null;
        try {
            found = yield ((!) github).get_github_device_requests();
        } catch (Error e) {
            debug("Couldn't read device requests: %s", e.message); // the next check tries again
        }
        if (current != generation) return;
        checking = false;
        if (found != null) take((!) found);
    }

    // What a tool has just read. Its reader has seen those of the project it shows.
    public void read_by_owner(GitHubDeviceRequests found, string project_id) {
        foreach (var request in found.pending) {
            if (request.project_id == project_id) told.add(key_of(request));
        }
        take(found);
    }

    public bool waiting_for(string project_id) {
        foreach (var request in pending) {
            if (request.project_id == project_id) return true;
        }
        return false;
    }

    private void take(GitHubDeviceRequests found) {
        pending = found.pending;
        var fresh = new Gee.ArrayList<GitHubDeviceRequest>();
        foreach (var request in found.pending) {
            // One that can sync already was approved here or elsewhere, and only needs finishing.
            if (told.add(key_of(request)) && !request.has_access) fresh.add(request);
        }
        changed();
        if (fresh.size > 0) arrived(fresh);
        var was_read = read_once;
        read_once = true;
        foreach (var device in found.removed) {
            var key = "%s %s %s %lld".printf(device.project_id, device.login, device.device_name, device.removed_at);
            if (known_removals.add(key) && was_read) removed(device);
        }
    }

    private void stop() {
        if (timer != 0) {
            scheduler.cancel(timer);
            timer = 0;
        }
    }

    // Static, so that the timer doesn't keep this alive.
    private static uint start(IScheduler scheduler, DeviceRequestNotices notices) {
        var weak_notices = WeakRef(notices);
        return scheduler.schedule_repeating(CHECK_MS, () => {
            var alive = weak_notices.get() as DeviceRequestNotices;
            if (alive == null) return Source.REMOVE;
            ((!) alive).check.begin();
            return Source.CONTINUE;
        });
    }

    private static string key_of(GitHubDeviceRequest request) {
        return "%s#%d".printf(request.project_id, request.issue_number);
    }
}

}
