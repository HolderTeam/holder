namespace HolderLinux {

public class GitSyncApplyFlowResult : Object {
    public string summary_text { get; construct; }
    public string toast_message { get; construct; }
    public GitSyncNowOutcome? sync_outcome { get; construct; }
    public bool remote_saved { get; construct; }
    // What testing the address found, such as "reachable"; empty when it wasn't tested.
    public string test_status { get; construct; }
    // Why the project isn't in sync with the remote; empty when it is.
    public string problem { get; construct; }
    // Whether another of the person's devices already trusts the key the server showed.
    public bool trusted_elsewhere { get; construct; }

    public GitSyncApplyFlowResult(string summary_text,
                                  string toast_message,
                                  bool remote_saved,
                                  GitSyncNowOutcome? sync_outcome = null,
                                  string test_status = "",
                                  string problem = "",
                                  bool trusted_elsewhere = false) {
        Object(summary_text: summary_text, toast_message: toast_message, remote_saved: remote_saved,
               sync_outcome: sync_outcome, test_status: test_status, problem: problem,
               trusted_elsewhere: trusted_elsewhere);
    }
}

public class GitSyncController : Object {
    private GitSyncService service;

    public signal void activity_requested(string kind,
                                          string message,
                                          string? project_id,
                                          string? card_id,
                                          ActivityDetails? details);

    public GitSyncController(GitSyncService? service = null) {
        this.service = service ?? new GitSyncService();
    }

    public async GitCommandResult run_command(string[] argv) {
        return yield service.run_command(argv);
    }

    public async GitCommandResult generate_ssh_key(string email, string key_path) {
        return yield service.generate_ssh_key(email, key_path);
    }

    public async GitRemoteApplyResult configure_remote_and_sync(IHolderApi api,
                                                                 string project_id,
                                                                 string remote_url,
                                                                 string branch,
                                                                 string? expected_remote) throws Error {
        return yield service.configure_remote_and_sync(api, project_id, remote_url, branch, expected_remote);
    }

    private static string format_push_commit_suffix(GitPushResult push_result) {
        var commit = push_result.local_head_commit.strip();
        if (commit.length == 0) {
            return "";
        }
        return " [local_head_commit=%s]".printf(commit);
    }

    private GitSyncNowOutcome? setup_sync_outcome(GitRemoteApplyResult result, StringBuilder status) {
        var sync = result.sync_result;
        if (sync != null) {
            status.append("Pull: %s.\n".printf(sync.pull.status));
            var outcome = GitSyncOutcomes.for_sync_result(sync);
            if (result.remote_note == "") {
                return outcome;
            }
            return new GitSyncNowOutcome(outcome.toast_message, outcome.error_title,
                outcome.error_details + "\n" + result.remote_note, outcome.pull_succeeded);
        }
        if (result.setup_error != "") {
            return new GitSyncNowOutcome("", "Git setup failed", result.setup_error + "\n" + result.remote_note);
        }
        if (result.remote_note != "") {
            var push = result.push_result;
            var details = push?.error_message ?? "";
            if (details.strip() == "" && push != null) {
                details = "Push status: %s.".printf(push.status);
            }
            return new GitSyncNowOutcome("", "Git push failed", (details + "\n" + result.remote_note).strip());
        }
        return null;
    }

    public async GitSyncApplyFlowResult apply_project_git_remote_and_sync(IHolderApi api,
                                                                           Project selected_project,
                                                                           string remote_url,
                                                                           string branch) throws Error {
        var apply_result = yield configure_remote_and_sync(
            api,
            selected_project.project_id,
            remote_url,
            branch,
            selected_project.git_remote_url
        );

        var test_result = apply_result.test_result;
        var push_result = apply_result.push_result;

        var lines = new StringBuilder();
        lines.append("Project: %s\n".printf(selected_project.name));
        lines.append("Remote: %s\n".printf(remote_url));
        if (branch.length > 0) {
            lines.append("Branch: %s\n".printf(branch));
        }
        if (test_result != null) {
            lines.append("\nRemote test: %s".printf(test_result.status));
            if (test_result.error_message.strip().length > 0) {
                lines.append(" (%s)".printf(test_result.error_message.strip()));
            }
            lines.append("\n");
        } else {
            lines.append("\nRemote test: not run\n");
        }

        var sync_outcome = setup_sync_outcome(apply_result, lines);
        var toast_message = "";
        if (push_result != null) {
            lines.append("Push: %s".printf(push_result.status));
            if (push_result.error_message.strip().length > 0) {
                lines.append(" (%s)".printf(push_result.error_message.strip()));
            }
            if (push_result.next_action.strip().length > 0) {
                lines.append("\nNext action: %s".printf(push_result.next_action));
            }
            if ((sync_outcome == null || sync_outcome.error_title == "") &&
                (push_result.status == "pushed" || push_result.status == "up_to_date")) {
                toast_message = test_result?.remote_has_head == true && branch != ""
                    ? "Git remote configured."
                    : "Git remote configured and synced.";
            }
            activity_requested(
                "result.git.push",
                "Git push result: %s%s".printf(
                    push_result.status,
                    format_push_commit_suffix(push_result)
                ),
                selected_project.project_id,
                null,
                new GitPushDetails(
                    push_result.status,
                    push_result.local_head_commit,
                    push_result.branch
                )
            );
        } else {
            lines.append("Push: not run");
        }

        if (apply_result.remote_note != "") {
            lines.append("\n" + apply_result.remote_note);
        }
        var problem = "";
        if (sync_outcome != null && sync_outcome.error_title != "") {
            problem = sync_outcome.error_details.strip();
        } else if (push_result == null) {
            problem = test_result?.error_message?.strip() ?? "";
        } else if (push_result.status != "pushed" && push_result.status != "up_to_date") {
            problem = push_result.error_message.strip() != "" ? push_result.error_message.strip()
                                                              : "Push status: %s.".printf(push_result.status);
        }
        return new GitSyncApplyFlowResult(lines.str.strip(), toast_message, apply_result.remote_saved, sync_outcome,
                                          test_result?.status ?? "", problem,
                                          test_result?.trusted_elsewhere ?? false);
    }

    public async GitSyncNowOutcome sync_now_flow(IHolderApi api, string project_id) throws Error {
        var result = yield api.sync_project_git(project_id);
        return GitSyncOutcomes.for_sync_result(result);
    }
}

}
