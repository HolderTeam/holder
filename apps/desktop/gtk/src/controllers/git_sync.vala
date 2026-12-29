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

public class GitHubCliAutoSyncFlowResult : Object {
    public string status_text { get; construct; }
    public bool remote_saved { get; construct; }
    public string toast_message { get; construct; }
    public GitSyncNowOutcome? sync_outcome { get; construct; }
    public string error_title { get; construct; }
    public string error_details { get; construct; }

    public GitHubCliAutoSyncFlowResult(string status_text,
                                       string toast_message = "",
                                       string error_title = "",
                                       string error_details = "",
                                       GitSyncNowOutcome? sync_outcome = null,
                                       bool remote_saved = false) {
        Object(
            status_text: status_text,
            remote_saved: remote_saved,
            toast_message: toast_message,
            sync_outcome: sync_outcome,
            error_title: error_title,
            error_details: error_details
        );
    }
}

public class GitHubGuidedSyncFlowResult : Object {
    public string status_text { get; construct; }
    public string toast_message { get; construct; }
    public GitSyncNowOutcome? sync_outcome { get; construct; }
    public bool remote_saved { get; construct; }

    public GitHubGuidedSyncFlowResult(string status_text,
                                      string toast_message,
                                      bool remote_saved,
                                      GitSyncNowOutcome? sync_outcome = null) {
        Object(status_text: status_text, toast_message: toast_message, remote_saved: remote_saved,
               sync_outcome: sync_outcome);
    }
}

public class GitHubRepoVerifyFlowResult : Object {
    public bool exists { get; construct; }
    public string status_text { get; construct; }
    public string error_title { get; construct; }
    public string error_details { get; construct; }
    public string push_intro_text { get; construct; }

    public GitHubRepoVerifyFlowResult(bool exists,
                                      string status_text,
                                      string error_title = "",
                                      string error_details = "",
                                      string push_intro_text = "") {
        Object(
            exists: exists,
            status_text: status_text,
            error_title: error_title,
            error_details: error_details,
            push_intro_text: push_intro_text
        );
    }
}

public class GitSyncController : Object {
    private GitSyncService service;
    private Settings? settings;

    public signal void activity_requested(string kind,
                                          string message,
                                          string? project_id,
                                          string? card_id,
                                          ActivityDetails? details);

    public GitSyncController(GitSyncService? service = null) {
        this.service = service ?? new GitSyncService();
    }

    public void set_settings(Settings? settings) {
        this.settings = settings;
    }

    public string get_saved_github_username() {
        if (settings == null) {
            return "";
        }
        return settings.get_string(AppSettings.KEY_GIT_GITHUB_USERNAME).strip();
    }

    public void set_saved_github_username(string username) {
        if (settings == null) {
            return;
        }
        settings.set_string(AppSettings.KEY_GIT_GITHUB_USERNAME, username);
    }

    public string normalize_repository_name(string project_name) {
        var name = project_name.strip();
        if (name.length == 0) {
            return "";
        }

        var out_name = new StringBuilder();
        for (int i = 0; i < name.length; i++) {
            var c = name.get_char(i);
            if ((c >= 'a' && c <= 'z') ||
                (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') ||
                c == '-' || c == '_' || c == '.') {
                out_name.append_unichar(c);
                continue;
            }
            if (c == ' ' || c == '/' || c == '\\') {
                out_name.append_c('-');
            }
        }

        return out_name.str.strip();
    }

    public string fill_remote_template(string template_text,
                                       string namespace_value,
                                       string repo_value,
                                       string host_value) {
        var output = template_text;
        output = output.replace("{owner}", namespace_value);
        output = output.replace("{workspace}", namespace_value);
        output = output.replace("{user}", namespace_value);
        output = output.replace("{org}", namespace_value);
        output = output.replace("{project}", namespace_value);
        output = output.replace("{repo}", repo_value);
        output = output.replace("{host}", host_value);
        output = output.replace("{region}", host_value);
        return output;
    }

    public async GitHubCliState detect_github_cli_state() {
        return yield service.detect_github_cli_state();
    }

    public async GitRepoCheckResult check_repository_exists_via_ssh(string username,
                                                                    string repo_name) {
        return yield service.check_repository_exists_via_ssh(username, repo_name);
    }

    public async GitRepoCreateResult create_private_repo_and_verify(string username,
                                                                    string repo_name) {
        return yield service.create_private_repo_and_verify(username, repo_name);
    }

    public async string probe_github_ssh() {
        return yield service.probe_github_ssh();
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

    public async GitHubCliAutoSyncFlowResult run_github_cli_auto_sync_flow(IHolderApi api,
                                                                            Project selected_project,
                                                                            string username) throws Error {
        yield GitSyncService.require_unconfigured_project(api, selected_project.project_id);
        var repo_name = normalize_repository_name(selected_project.name ?? "");
        if (repo_name.length == 0) {
            throw new IOError.FAILED(
                "Project name does not produce a valid repository name. Rename project or use manual setup."
            );
        }

        var create_result = yield create_private_repo_and_verify(username, repo_name);
        if (!create_result.exists) {
            var details = GitSyncGuided.create_failure_details(create_result.details);
            return new GitHubCliAutoSyncFlowResult(
                "GitHub CLI setup failed: %s".printf(details),
                "",
                "GitHub CLI setup failed",
                details
            );
        }

        var remote_url = GitSyncGuided.github_ssh_remote(username, repo_name);
        var apply_result = yield configure_remote_and_sync(
            api,
            selected_project.project_id,
            remote_url,
            "",
            null
        );
        var test_result = apply_result.test_result;
        var push_result = apply_result.push_result;

        var status = new StringBuilder();
        status.append("GitHub CLI: %s repo `%s/%s`. ".printf(
            create_result.created_ok ? "created" : "using existing",
            username,
            repo_name
        ));
        if (test_result != null) {
            status.append("Remote test: %s".printf(test_result.status));
            if (test_result.error_message.strip().length > 0) {
                status.append(" (%s)".printf(test_result.error_message.strip()));
            }
            status.append(". ");
        }

        var sync_outcome = setup_sync_outcome(apply_result, status);
        var toast_message = "";
        if (push_result != null) {
            status.append("Push: %s".printf(push_result.status));
            if (push_result.error_message.strip().length > 0) {
                status.append(" (%s)".printf(push_result.error_message.strip()));
            }
            status.append(".");
            if ((sync_outcome == null || sync_outcome.error_title == "") &&
                (push_result.status == "pushed" || push_result.status == "up_to_date")) {
                toast_message = "GitHub CLI sync setup completed.";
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
            status.append("Push not run.");
        }

        if (test_result?.status != "reachable") {
            return new GitHubCliAutoSyncFlowResult(status.str, "", "Could not connect to repository",
                status.str);
        }
        if (apply_result.remote_note != "") {
            status.append("\n" + apply_result.remote_note);
        }
        return new GitHubCliAutoSyncFlowResult(status.str, toast_message, "", "", sync_outcome, apply_result.remote_saved);
    }

    public async GitHubGuidedSyncFlowResult run_github_guided_sync_flow(IHolderApi api,
                                                                         Project selected_project,
                                                                         string username,
                                                                         string repo_name) throws Error {
        yield GitSyncService.require_unconfigured_project(api, selected_project.project_id);
        var remote_url = GitSyncGuided.github_ssh_remote(username, repo_name);
        var apply_result = yield configure_remote_and_sync(
            api,
            selected_project.project_id,
            remote_url,
            "",
            null
        );
        var test_result = apply_result.test_result;
        var push_result = apply_result.push_result;

        Project? refreshed_project = null;
        try {
            refreshed_project = yield GitSyncService.read_setup_project(api, selected_project.project_id);
        } catch (Error e) {
            // Sync already finished. Its result is also enough to refresh the cards.
        }

        var lines = new StringBuilder();
        if (test_result != null) {
            lines.append("Remote test: %s".printf(test_result.status));
            if (test_result.error_message.strip().length > 0) {
                lines.append(" (%s)".printf(test_result.error_message.strip()));
            }
            lines.append("\n");
        } else {
            lines.append("Remote test: not run\n");
        }

        var sync_outcome = setup_sync_outcome(apply_result, lines);
        var toast_message = "";
        if (push_result != null) {
            lines.append("Push: %s".printf(push_result.status));
            if (push_result.error_message.strip().length > 0) {
                lines.append(" (%s)".printf(push_result.error_message.strip()));
            }
            lines.append("\n");
            if (push_result.next_action.strip().length > 0) {
                lines.append("Next action: %s\n".printf(push_result.next_action));
            }
            if ((sync_outcome == null || sync_outcome.error_title == "") &&
                (push_result.status == "pushed" || push_result.status == "up_to_date")) {
                toast_message = "Git sync setup completed.";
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
            lines.append("Push: not run\n");
        }

        if (refreshed_project != null) {
            lines.append("\n");
            lines.append("Sync state: ");
            var status = refreshed_project.sync.last_push_status.strip();
            lines.append(status.length > 0 ? status : "unknown");
            lines.append("\n");
            lines.append("Last push: ");
            lines.append(format_sync_time(
                refreshed_project.sync.has_last_push_at,
                refreshed_project.sync.last_push_at
            ));
            lines.append("\n");
            lines.append("Push retry count: %d\n".printf(refreshed_project.sync.retry_count));
            lines.append("Pull retry count: %d".printf(refreshed_project.sync.pull_retry_count));
            if (refreshed_project.sync.last_sync_error.strip().length > 0) {
                lines.append("\n");
                lines.append("Error: %s".printf(refreshed_project.sync.last_sync_error));
            }
        }

        if (apply_result.remote_note != "") {
            lines.append("\n" + apply_result.remote_note);
        }
        return new GitHubGuidedSyncFlowResult(lines.str.strip(), toast_message,
            apply_result.remote_saved, sync_outcome);
    }

    public async GitHubRepoVerifyFlowResult verify_github_repository_exists_flow(string username,
                                                                                  string repo_name) {
        var repo_check = yield check_repository_exists_via_ssh(username, repo_name);
        if (repo_check.exists) {
            return new GitHubRepoVerifyFlowResult(
                true,
                "Repository found on GitHub.",
                "",
                "",
                GitSyncGuided.push_intro_text(username, repo_name)
            );
        }

        var details = repo_check.error_text.length > 0 ? repo_check.error_text : "Repository not found.";
        return new GitHubRepoVerifyFlowResult(
            false,
            details,
            "Repository check failed",
            "Could not find https://github.com/%s/%s . Create it first, then click Next again."
                .printf(username, repo_name)
        );
    }

    public GitRemoteSetupValidationResult validate_remote_setup_inputs(Project? selected_project,
                                                                       IHolderApi? api,
                                                                       string remote_url) {
        var base_result = GitSyncValidation.project_and_api(selected_project, api != null);
        if (!base_result.ok) {
            return base_result;
        }
        if (remote_url.strip().length == 0) {
            return new GitRemoteSetupValidationResult(false, true, "Remote URL is required.");
        }
        return new GitRemoteSetupValidationResult(true);
    }

    public async GitHubRepoVerifyFlowResult create_guided_repository_flow(string username,
                                                                           string repo_name) {
        var create_result = yield create_private_repo_and_verify(username, repo_name);
        if (create_result.exists) {
            return new GitHubRepoVerifyFlowResult(
                true,
                GitSyncGuided.repo_create_status(create_result.created_ok),
                "",
                "",
                GitSyncGuided.push_intro_text(username, repo_name)
            );
        }

        var details = GitSyncGuided.create_failure_details(create_result.details);
        return new GitHubRepoVerifyFlowResult(
            false,
            details,
            "GitHub CLI repository creation failed",
            details
        );
    }

    public async GitSyncNowOutcome sync_now_flow(IHolderApi api, string project_id) throws Error {
        var result = yield api.sync_project_git(project_id);
        return GitSyncOutcomes.for_sync_result(result);
    }

    private string format_sync_time(bool has_timestamp, int64 timestamp) {
        if (!has_timestamp || timestamp <= 0) {
            return "never";
        }
        return "%lld".printf(timestamp);
    }
}

}
