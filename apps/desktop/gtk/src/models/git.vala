namespace HolderLinux {

public class GitTestRemoteResult : Object {
    public string project_id { get; construct; }
    public string remote_url { get; construct; }
    public string status { get; construct; }
    public bool remote_has_head { get; construct; }
    public string error_message { get; construct; }
    // Whether another of the person's devices already trusts the key the server showed.
    public bool trusted_elsewhere { get; construct; }
    // That key, as its type and base64, when this device doesn't trust it. Otherwise empty.
    public string server_key { get; construct; }

    public GitTestRemoteResult(string project_id,
                               string remote_url,
                               string status,
                               bool remote_has_head,
                               string error_message,
                               bool trusted_elsewhere = false,
                               string server_key = "") {
        Object(
            project_id: project_id,
            remote_url: remote_url,
            status: status,
            remote_has_head: remote_has_head,
            error_message: error_message,
            trusted_elsewhere: trusted_elsewhere,
            server_key: server_key
        );
    }
}

// A push's outcome: its push phase, with the branch it was asked for.
public class GitPushResult : Object {
    public string project_id { get; construct; }
    public string remote_url { get; construct; }
    public string branch { get; construct; }
    public string status { get; construct; }
    public int ahead_count { get; construct; }
    public int behind_count { get; construct; }
    public string local_head_commit { get; construct; }
    public string error_message { get; construct; }
    public string next_action { get; construct; }

    public GitPushResult(string project_id,
                         string remote_url,
                         string branch,
                         string status,
                         int ahead_count,
                         int behind_count,
                         string local_head_commit,
                         string error_message,
                         string next_action) {
        Object(
            project_id: project_id,
            remote_url: remote_url,
            branch: branch,
            status: status,
            ahead_count: ahead_count,
            behind_count: behind_count,
            local_head_commit: local_head_commit,
            error_message: error_message,
            next_action: next_action
        );
    }
}

public class GitPullPhase : Object {
    public bool attempted { get; construct; }
    public string status { get; construct; }
    public int conflicts_resolved { get; construct; }
    public int hidden_cards_repaired { get; construct; }
    public string error_message { get; construct; }
    // What the pull changed; empty when it failed or changed nothing.
    public GitPullChanges changes { get; set; default = new GitPullChanges(); }

    public GitPullPhase(bool attempted, string status, int conflicts_resolved,
                        int hidden_cards_repaired, string error_message) {
        Object(attempted: attempted, status: status, conflicts_resolved: conflicts_resolved,
               hidden_cards_repaired: hidden_cards_repaired, error_message: error_message);
    }
}

public class GitSyncResult : Object {
    public GitPullPhase pull { get; construct; }
    public bool push_attempted { get; construct; }
    public GitPushResult push { get; construct; }

    public GitSyncResult(GitPullPhase pull, bool push_attempted, GitPushResult push) {
        Object(pull: pull, push_attempted: push_attempted, push: push);
    }
}

public class GitPushDetails : ActivityDetails {
    public string status { get; construct; }
    public string local_head_commit { get; construct; }
    public string branch { get; construct; }

    public GitPushDetails(string status, string local_head_commit, string branch) {
        Object(status: status, local_head_commit: local_head_commit, branch: branch);
    }
}

}
