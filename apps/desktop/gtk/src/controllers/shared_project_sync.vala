namespace HolderLinux {

// Syncing a project straight after GitHub gave access to it, which can take GitHub a moment.
public class SharedProjectSync : Object {
    public const uint RETRY_MS = 1500;
    private const int TRIES = 6;

    // Why it still fails after a few tries; empty once it worked. Someone who can only read a
    // project never gets to push.
    public static async string run(IHolderApi api, string project_id, bool needs_push, uint retry_ms) {
        var problem = "";
        for (var tried = 0; tried < TRIES; tried++) {
            if (tried > 0) {
                yield wait(retry_ms);
            }
            try {
                var synced = yield api.sync_project_git(project_id);
                var pushed = synced.push.status == "pushed" || synced.push.status == "up_to_date";
                if (synced.pull.status == "succeeded" && (pushed || !needs_push)) {
                    return "";
                }
                problem = synced.pull.error_message != "" ? synced.pull.error_message : synced.push.error_message;
            } catch (Error e) {
                problem = e.message;
            }
        }
        return problem != "" ? problem : "The server didn't take the changes.";
    }

    private static async void wait(uint ms) {
        Timeout.add(ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }
}

}
