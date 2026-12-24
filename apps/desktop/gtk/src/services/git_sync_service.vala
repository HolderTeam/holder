namespace HolderLinux {

#if HOLDER_WINDOWS
[CCode (cname = "holder_windows_capture_async", finish_name = "holder_windows_capture_finish")]
private extern static async string capture_windows_command(
    [CCode (array_length = false, array_null_terminated = true)] string[] argv,
    out int exit_code
) throws Error;
#endif

public class GitCommandResult : Object {
    public int exit_code { get; construct; }
    public string output { get; construct; }

    public GitCommandResult(int exit_code, string output) {
        Object(exit_code: exit_code, output: output);
    }
}

public class GitHubCliState : Object {
    public bool available { get; construct; }
    public bool authenticated { get; construct; }
    public string login { get; construct; }
    public string details { get; construct; }

    public GitHubCliState(bool available, bool authenticated, string login, string details) {
        Object(available: available, authenticated: authenticated, login: login, details: details);
    }
}

public class GitRepoCheckResult : Object {
    public bool exists { get; construct; }
    public string error_text { get; construct; }

    public GitRepoCheckResult(bool exists, string error_text) {
        Object(exists: exists, error_text: error_text);
    }
}

public class GitRepoCreateResult : Object {
    public bool created_ok { get; construct; }
    public bool exists { get; construct; }
    public string details { get; construct; }

    public GitRepoCreateResult(bool created_ok, bool exists, string details) {
        Object(created_ok: created_ok, exists: exists, details: details);
    }
}

public errordomain GitRemoteSetupError {
    REMOTE_SAVED
}

public class GitRemoteApplyResult : Object {
    public GitTestRemoteResult? test_result { get; construct; }
    public GitPushResult? push_result { get; construct; }
    public GitSyncResult? sync_result { get; construct; }
    public bool remote_saved { get; construct; }
    public string remote_note { get; construct; }
    public string setup_error { get; construct; }

    public GitRemoteApplyResult(GitTestRemoteResult? test_result,
                                GitPushResult? push_result,
                                GitSyncResult? sync_result = null,
                                bool retain_remote = true,
                                string remote_note = "",
                                string setup_error = "") {
        Object(test_result: test_result, push_result: push_result, sync_result: sync_result,
               remote_saved: retain_remote && test_result?.status == "reachable",
               remote_note: remote_note, setup_error: setup_error);
    }
}

public class GitSyncService : Object {
    public virtual async GitCommandResult run_command(string[] argv) {
#if HOLDER_WINDOWS
        try {
            int status;
            var output = yield capture_windows_command(argv, out status);
            return new GitCommandResult(status, output.strip());
        } catch (Error e) {
            return new GitCommandResult(-1, e.message);
        }
#else
        try {
            var proc = new Subprocess.newv(argv,
                SubprocessFlags.STDOUT_PIPE | SubprocessFlags.STDERR_PIPE);
            string? stdout_buf = null;
            string? stderr_buf = null;
            yield proc.communicate_utf8_async(null, null, out stdout_buf, out stderr_buf);
            var out_text = (stdout_buf ?? "").strip();
            var err_text = (stderr_buf ?? "").strip();
            var combined = "";
            if (out_text.length > 0 && err_text.length > 0) {
                combined = "%s\n%s".printf(out_text, err_text);
            } else {
                combined = out_text.length > 0 ? out_text : err_text;
            }
            return new GitCommandResult(proc.get_exit_status(), combined);
        } catch (Error e) {
            return new GitCommandResult(-1, e.message);
        }
#endif
    }

    public virtual async GitHubCliState detect_github_cli_state() {
        var auth = yield run_command({
            "gh",
            "auth",
            "status",
            "-h",
            "github.com"
        });
        if (auth.exit_code < 0) {
            return new GitHubCliState(false, false, "", auth.output);
        }
        if (auth.exit_code != 0) {
            return new GitHubCliState(true, false, "", auth.output);
        }

        var login = yield run_command({
            "gh",
            "api",
            "user",
            "-q",
            ".login"
        });
        if (login.exit_code != 0) {
            return new GitHubCliState(true, false, "", login.output);
        }
        var username = login.output.strip();
        if (username.length == 0) {
            return new GitHubCliState(true, false, "", "GitHub CLI returned an empty username.");
        }
        return new GitHubCliState(true, true, username, "");
    }

    public virtual async GitRepoCheckResult check_repository_exists_via_ssh(string username,
                                                                            string repo_name) {
        var remote = "git@github.com:%s/%s.git".printf(username, repo_name);
        var result = yield run_command({
            "git",
            "ls-remote",
            remote
        });
        if (result.exit_code == 0) {
            return new GitRepoCheckResult(true, "");
        }
        var details = result.output.strip();
        if (details.length == 0) {
            details = "Repository not reachable over SSH.";
        }
        return new GitRepoCheckResult(
            false,
            "Could not verify %s via SSH. %s".printf(remote, details)
        );
    }

    public virtual async GitRepoCreateResult create_private_repo_and_verify(string username,
                                                                             string repo_name) {
        var create = yield run_command({
            "gh",
            "repo",
            "create",
            "%s/%s".printf(username, repo_name),
            "--private",
            "--disable-issues",
            "--disable-wiki"
        });
        // GitHub CLI verifies existence; the daemon checks the SSH transport when syncing.
        // A failed create can still mean that this repository already exists.
        var check = yield run_command({
            "gh", "repo", "view", "%s/%s".printf(username, repo_name),
            "--json", "nameWithOwner"
        });
        var details = create.output.strip();
        if (check.exit_code == 0) {
            return new GitRepoCreateResult(create.exit_code == 0, true, "");
        }
        if (create.exit_code == 0 || details.length == 0) {
            details = "Could not verify %s/%s on GitHub. %s".printf(
                username, repo_name, check.output.strip());
        }
        return new GitRepoCreateResult(create.exit_code == 0, false, details);
    }

    public virtual async string probe_github_ssh() {
        var probe = yield run_command({
            "ssh",
            "-o", "BatchMode=yes",
            "-o", "StrictHostKeyChecking=accept-new",
            "-o", "ConnectTimeout=5",
            "-T",
            "git@github.com"
        });
        return probe.output;
    }

    public virtual async GitCommandResult generate_ssh_key(string email, string key_path) {
        return yield run_command({
            "ssh-keygen",
            "-t", "ed25519",
            "-C", email,
            "-f", key_path,
            "-N", ""
        });
    }

    public static async Project read_setup_project(IHolderApi api, string project_id) throws Error {
        var projects = yield api.list_projects();
        foreach (var project in projects) {
            if (project.project_id == project_id) {
                return project;
            }
        }
        throw new IOError.NOT_FOUND("The selected project could not be found.");
    }

    public static async void require_unconfigured_project(IHolderApi api, string project_id) throws Error {
        var project = yield read_setup_project(api, project_id);
        if ((project.git_remote_url ?? "").strip() != "") {
            throw new IOError.EXISTS(
                "This project already has a repository. Use “Change remote” to choose a different one."
            );
        }
    }

    private async string restore_setup_remote(IHolderApi api,
                                              string project_id,
                                              string remote_url,
                                              string? previous_remote,
                                              out bool remote_saved) {
        remote_saved = true;
        try {
            var current = yield read_setup_project(api, project_id);
            if (current.git_remote_url != remote_url) {
                remote_saved = false;
                return "The project's saved repository changed during setup. Check the current URL.";
            }
        } catch (Error e) {
            return "Could not verify the saved URL before restoring the previous setting. " +
                   "The new URL may still be saved.\n" + e.message;
        }

        try {
            yield api.set_project_git_remote(project_id, previous_remote);
            remote_saved = false;
            return previous_remote != null
                ? "Previous repository restored."
                : "The new repository URL was cleared.";
        } catch (Error e) {
            try {
                var current = yield read_setup_project(api, project_id);
                remote_saved = current.git_remote_url == remote_url;
                if (current.git_remote_url == previous_remote) {
                    return previous_remote != null
                        ? "Previous repository restored."
                        : "The new repository URL was cleared.";
                }
                if (remote_saved) {
                    return "Could not restore the previous setting. The new repository is still saved.\n" + e.message;
                }
                return "Could not restore the previous setting. The saved URL changed during setup.\n" + e.message;
            } catch (Error read_error) {
                return "Could not confirm the restore. The new repository may still be saved.\n" + e.message;
            }
        }
    }

    public virtual async GitRemoteApplyResult configure_remote_and_sync(IHolderApi api,
                                                                         string project_id,
                                                                         string remote_url,
                                                                         string branch,
                                                                         string? expected_remote) throws Error {
        var test_result = yield api.test_project_git_remote(project_id, remote_url);
        if (test_result.status != "reachable") {
            return new GitRemoteApplyResult(test_result, null);
        }

        // Probe and GitHub setup can take a while. Check the URL again before writing it.
        var project = yield read_setup_project(api, project_id);
        var previous_remote = (project.git_remote_url ?? "").strip();
        if (previous_remote != (expected_remote ?? "").strip()) {
            throw new IOError.BUSY("The saved repository changed during setup. Review its URL and try again.");
        }

        var history = api as IProjectHistoryApi;
        bool pulling = test_result.remote_has_head && branch.strip() == "";
        bool replacing = previous_remote != "" && previous_remote != remote_url;
        bool can_revert = replacing || (previous_remote == "" && pulling);
        string? previous_setting = previous_remote != "" ? previous_remote : null;
        ProjectHistoryPage? baseline = null;

        yield api.set_project_git_remote(project_id, remote_url);
        if (can_revert && history != null) {
            try {
                // The URL save can itself commit project metadata. Compare from the saved state.
                baseline = yield history.list_project_history(project_id, 1);
            } catch (Error e) {
                bool remote_saved;
                var note = yield restore_setup_remote(api, project_id, remote_url, previous_setting, out remote_saved);
                return new GitRemoteApplyResult(test_result, null, null, remote_saved, note,
                    "Could not read project history. Setup sync was not started.\n" + e.message);
            }
        }

        GitSyncResult? sync_result = null;
        GitPushResult? push_result = null;
        try {
            if (pulling) {
                sync_result = yield api.sync_project_git(project_id);
                push_result = sync_result.push_attempted ? sync_result.push : null;
            } else {
                // The daemon's pull follows the remote default. A named branch is a push target.
                push_result = yield api.push_project_git(project_id, branch, true);
            }
        } catch (Error e) {
            // A transport error doesn't tell us whether the daemon has applied the pull or push.
            throw new GitRemoteSetupError.REMOTE_SAVED(e.message);
        }

        bool pull_failed = sync_result != null && sync_result.pull.status != "succeeded";
        bool push_failed = push_result?.status != "pushed" && push_result?.status != "up_to_date";
        bool remote_saved = true;
        string note = "";
        if (can_revert && (pull_failed || (replacing && push_failed))) {
            if (history == null || baseline == null) {
                note = "Could not verify local history. The new repository is still saved.";
            } else {
                try {
                    var after_sync = yield history.list_project_history(project_id, 1);
                    if (after_sync.head_oid == baseline.head_oid) {
                        note = yield restore_setup_remote(api, project_id, remote_url, previous_setting, out remote_saved);
                    } else {
                        note = "Local history changed during setup. The new repository is still saved.";
                    }
                } catch (Error e) {
                    note = "Could not verify local history after syncing. The new repository is still saved.\n" + e.message;
                }
            }
        }
        return new GitRemoteApplyResult(test_result, push_result, sync_result, remote_saved, note);
    }
}

}
