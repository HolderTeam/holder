namespace HolderLinux {

// What Project Settings → Sync says about a project's server.
public class SyncText : Object {
    private static string host(string address) {
        string host, port;
        if (ServerIdentity.parse_address(address, out host, out port)) return host;
        var parts = GitSyncPresenter.web_url_from_remote(address).split("/");
        return parts.length > 2 ? parts[2] : "";
    }

    public static string server(string address) {
        var host = host(address);
        switch (host) {
        case "github.com": return "GitHub";
        case "gitlab.com": return "GitLab";
        case "": return "Git Server";
        default: return host;
        }
    }

    // The repository without its server, such as alice/notes.
    public static string repository(string address) {
        var url = GitSyncPresenter.web_url_from_remote(address);
        var start = url.index_of("://");
        var slash = start < 0 ? -1 : url.index_of("/", start + 3);
        return slash < 0 ? address : url.substring(slash + 1);
    }

    public static string summary(Project project) {
        var address = (project.git_remote_url ?? "").strip();
        return address == "" ? "Only on this device" : server(address);
    }

    public static string state(Project project, int64 now) {
        var sync = project.sync;
        if (problem(project) != "") return "Couldn't sync";
        if (sync.uncommitted_changes_count > 0 || sync.unpushed_commits_count > 0) return "Changes waiting";
        var pushed = sync.has_last_push_at ? sync.last_push_at : 0;
        var pulled = sync.has_last_pull_at ? sync.last_pull_at : 0;
        var latest = int64.max(pushed, pulled);
        return latest > 0 ? "Synced %s".printf(ago(now - latest)) : "Not synced yet";
    }

    // Why the last sync failed; empty when it didn't.
    public static string problem(Project project) {
        var sync = project.sync;
        var error = sync.last_sync_error.strip();
        if (error != "") return error;
        foreach (var status in new string[] { sync.last_push_status.down(), sync.last_pull_status.down() }) {
            if (status == "auth_failed") return "The server didn't let Holder in.";
            if (GitSyncPresenter.is_failed_status(status)) return "The last sync didn't finish.";
        }
        return "";
    }

    private static string ago(int64 seconds) {
        if (seconds < 60) return "just now";
        if (seconds < 3600) return counted(seconds / 60, "minute");
        if (seconds < 86400) return counted(seconds / 3600, "hour");
        return counted(seconds / 86400, "day");
    }

    private static string counted(int64 count, string unit) {
        return "%lld %s%s ago".printf(count, unit, count == 1 ? "" : "s");
    }

    public static string what_is_safe(bool encrypted) {
        return encrypted
            ? "Your cards are locked before they leave this device, so the server can't read them."
            : "This project isn't encrypted, so anyone who can open its repository can read it.";
    }

    public static string stop_question(Project project) {
        return ("Your cards stay on this device, and the copy on %s stays there. Changes you make from now on " +
                "are only on this device.").printf(server((project.git_remote_url ?? "").strip()));
    }
}

}
