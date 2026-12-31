using GLib;

namespace HolderLinuxTests {

private class ScriptedGitSyncService : HolderLinux.GitSyncService {
    private Gee.HashMap<string, HolderLinux.GitCommandResult> scripted;
    public Gee.ArrayList<string> command_keys;

    public ScriptedGitSyncService() {
        scripted = new Gee.HashMap<string, HolderLinux.GitCommandResult>();
        command_keys = new Gee.ArrayList<string>();
    }

    private string key_for(string[] argv) {
        return string.joinv("\x1f", argv);
    }

    public void script(string[] argv, int exit_code, string output) {
        scripted.set(key_for(argv), new HolderLinux.GitCommandResult(exit_code, output));
    }

    public override async HolderLinux.GitCommandResult run_command(string[] argv) {
        var key = key_for(argv);
        command_keys.add(key);
        var result = scripted.get(key);
        if (result != null) {
            return result;
        }
        return new HolderLinux.GitCommandResult(-1, "unscripted");
    }
}

private string test_shell_path() {
    return Path.DIR_SEPARATOR_S == "\\" ? "sh" : "/bin/sh";
}

private string test_printf_path() {
    return Path.DIR_SEPARATOR_S == "\\" ? "printf" : "/usr/bin/printf";
}

private void test_run_command_success_captures_stdout() {
    var service = new HolderLinux.GitSyncService();
    bool done = false;

    service.run_command.begin({test_printf_path(), "hello"}, (obj, res) => {
        var result = service.run_command.end(res);
        assert(result.exit_code == 0);
        assert(result.output == "hello");
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_run_command_combines_stdout_and_stderr() {
    var service = new HolderLinux.GitSyncService();
    bool done = false;

    service.run_command.begin({test_shell_path(), "-lc", "printf 'out'; printf 'err' 1>&2"}, (obj, res) => {
        var result = service.run_command.end(res);
        assert(result.exit_code == 0);
        assert(result.output.contains("out"));
        assert(result.output.contains("err"));
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_run_command_stderr_only_returns_stderr() {
    var service = new HolderLinux.GitSyncService();
    bool done = false;

    service.run_command.begin({test_shell_path(), "-lc", "printf 'err-only' 1>&2"}, (obj, res) => {
        var result = service.run_command.end(res);
        assert(result.exit_code == 0);
        assert(result.output.contains("err-only"));
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_run_command_missing_binary_returns_error_result() {
    var service = new HolderLinux.GitSyncService();
    bool done = false;

    service.run_command.begin({"__holder_missing_command__"}, (obj, res) => {
        var result = service.run_command.end(res);
        assert(result.exit_code == -1);
        assert(result.output.length > 0);
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_configure_remote_and_sync_pushes_when_reachable() {
    var service = new HolderLinux.GitSyncService();
    var api = new MainControllerFakeApi();
    api.project_git_remote_url = null;
    api.test_project_git_remote_status = "reachable";
    bool done = false;

    service.configure_remote_and_sync.begin(api, "p1", "git@github.com:z/u.git", "cards", null, (obj, res) => {
        try {
            var result = service.configure_remote_and_sync.end(res);
            assert(api.set_project_git_remote_calls == 1);
            assert(api.test_project_git_remote_calls == 1);
            assert(api.push_project_git_calls == 1);
            assert(result.test_result != null);
            assert(result.push_result != null);
            assert(result.test_result.status == "reachable");
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_configure_remote_and_sync_skips_push_when_unreachable() {
    var service = new HolderLinux.GitSyncService();
    var api = new MainControllerFakeApi();
    api.project_git_remote_url = null;
    api.test_project_git_remote_status = "unreachable";
    bool done = false;

    service.configure_remote_and_sync.begin(api, "p1", "git@github.com:z/u.git", "cards", null, (obj, res) => {
        try {
            var result = service.configure_remote_and_sync.end(res);
            assert(api.set_project_git_remote_calls == 0);
            assert(api.test_project_git_remote_calls == 1);
            assert(api.push_project_git_calls == 0);
            assert(result.test_result != null);
            assert(result.push_result == null);
            assert(result.test_result.status == "unreachable");
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_generate_ssh_key_invokes_expected_command() {
    var service = new ScriptedGitSyncService();
    service.script(
        {"ssh-keygen", "-t", "ed25519", "-C", "user@example.com", "-f", "/tmp/id_ed25519", "-N", ""},
        0,
        "ok"
    );

    bool done = false;
    service.generate_ssh_key.begin("user@example.com", "/tmp/id_ed25519", (obj, res) => {
        var result = service.generate_ssh_key.end(res);
        assert(result.exit_code == 0);
        assert(result.output == "ok");
        assert(service.command_keys.size == 1);
        done = true;
    });

    assert(wait_for_condition(() => done));
}

private void test_configure_remote_and_sync_propagates_set_remote_failure() {
    var service = new HolderLinux.GitSyncService();
    var api = new MainControllerFakeApi();
    api.project_git_remote_url = null;
    api.fail_set_project_git_remote = true;
    bool done = false;
    bool got_error = false;

    service.configure_remote_and_sync.begin(api, "p1", "git@github.com:z/u.git", "cards", null, (obj, res) => {
        try {
            service.configure_remote_and_sync.end(res);
        } catch (Error e) {
            got_error = e.message.contains("set project git remote failed");
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_error);
    assert(api.set_project_git_remote_calls == 0);
    assert(api.test_project_git_remote_calls == 1);
    assert(api.push_project_git_calls == 0);
}

private void test_configure_remote_and_sync_propagates_test_remote_failure() {
    var service = new HolderLinux.GitSyncService();
    var api = new MainControllerFakeApi();
    api.project_git_remote_url = null;
    api.fail_test_project_git_remote = true;
    bool done = false;
    bool got_error = false;

    service.configure_remote_and_sync.begin(api, "p1", "git@github.com:z/u.git", "cards", null, (obj, res) => {
        try {
            service.configure_remote_and_sync.end(res);
        } catch (Error e) {
            got_error = e.message.contains("test project git remote failed");
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_error);
    assert(api.set_project_git_remote_calls == 0);
    assert(api.test_project_git_remote_calls == 0);
    assert(api.push_project_git_calls == 0);
}

private void test_configure_remote_and_sync_propagates_push_failure_when_reachable() {
    var service = new HolderLinux.GitSyncService();
    var api = new MainControllerFakeApi();
    api.project_git_remote_url = null;
    api.test_project_git_remote_status = "reachable";
    api.fail_push_project_git = true;
    bool done = false;
    bool got_error = false;

    service.configure_remote_and_sync.begin(api, "p1", "git@github.com:z/u.git", "cards", null, (obj, res) => {
        try {
            service.configure_remote_and_sync.end(res);
        } catch (Error e) {
            got_error = e.message.contains("push project git failed");
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_error);
    assert(api.set_project_git_remote_calls == 1);
    assert(api.test_project_git_remote_calls == 1);
    assert(api.push_project_git_calls == 0);
}

int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/git_sync_service/run_command_success_captures_stdout",
                  test_run_command_success_captures_stdout);
    Test.add_func("/git_sync_service/run_command_combines_stdout_and_stderr",
                  test_run_command_combines_stdout_and_stderr);
    Test.add_func("/git_sync_service/run_command_stderr_only_returns_stderr",
                  test_run_command_stderr_only_returns_stderr);
    Test.add_func("/git_sync_service/run_command_missing_binary_returns_error_result",
                  test_run_command_missing_binary_returns_error_result);
    Test.add_func("/git_sync_service/configure_remote_and_sync_pushes_when_reachable",
                  test_configure_remote_and_sync_pushes_when_reachable);
    Test.add_func("/git_sync_service/configure_remote_and_sync_skips_push_when_unreachable",
                  test_configure_remote_and_sync_skips_push_when_unreachable);
    Test.add_func("/git_sync_service/generate_ssh_key_invokes_expected_command",
                  test_generate_ssh_key_invokes_expected_command);
    Test.add_func("/git_sync_service/configure_remote_and_sync_propagates_set_remote_failure",
                  test_configure_remote_and_sync_propagates_set_remote_failure);
    Test.add_func("/git_sync_service/configure_remote_and_sync_propagates_test_remote_failure",
                  test_configure_remote_and_sync_propagates_test_remote_failure);
    Test.add_func("/git_sync_service/configure_remote_and_sync_propagates_push_failure_when_reachable",
                  test_configure_remote_and_sync_propagates_push_failure_when_reachable);

    return Test.run();
}

}
