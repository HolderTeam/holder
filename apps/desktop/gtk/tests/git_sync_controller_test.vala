using GLib;

private class FakeGitSyncService : HolderLinux.GitSyncService {
    public HolderLinux.GitCommandResult keygen_result =
        new HolderLinux.GitCommandResult(0, "generated");
    public HolderLinux.GitRemoteApplyResult apply_result =
        new HolderLinux.GitRemoteApplyResult(
            new HolderLinux.GitTestRemoteResult("p1", "r", "reachable", true, ""),
            new HolderLinux.GitPushResult("p1", "r", "cards", "pushed", 0, 0, "", "", "")
        );

    public int keygen_calls = 0;
    public int apply_calls = 0;
    public string last_email = "";
    public string last_key_path = "";
    public string last_project_id = "";
    public string last_remote_url = "";
    public string last_branch = "";
    public bool fail_apply = false;

    public override async HolderLinux.GitCommandResult generate_ssh_key(string email, string key_path) {
        keygen_calls++;
        last_email = email;
        last_key_path = key_path;
        return keygen_result;
    }

    public override async HolderLinux.GitRemoteApplyResult configure_remote_and_sync(HolderLinux.IHolderApi api,
                                                                                      string project_id,
                                                                                      string remote_url,
                                                                                      string branch,
                                                                                      string? expected_remote) throws Error {
        if (fail_apply) {
            throw new IOError.FAILED("apply failed");
        }
        apply_calls++;
        last_project_id = project_id;
        last_remote_url = remote_url;
        last_branch = branch;
        return apply_result;
    }
}

private void test_keygen_passthrough() {
    var service = new FakeGitSyncService();
    service.keygen_result = new HolderLinux.GitCommandResult(0, "generated");
    var controller = new HolderLinux.GitSyncController(service);

    bool keygen_done = false;
    controller.generate_ssh_key.begin("user@example.com", "/tmp/id", (obj, res) => {
        var result = controller.generate_ssh_key.end(res);
        assert(service.keygen_calls == 1);
        assert(service.last_email == "user@example.com");
        assert(service.last_key_path == "/tmp/id");
        assert(result.exit_code == 0);
        keygen_done = true;
    });
    assert(HolderLinuxTests.wait_for_condition(() => keygen_done));
}

private void test_configure_remote_and_sync_passthrough() {
    var service = new FakeGitSyncService();
    var controller = new HolderLinux.GitSyncController(service);
    var api = new HolderLinuxTests.MainControllerFakeApi();
    bool done = false;
    controller.configure_remote_and_sync.begin(api, "p42", "git@github.com:zeth/CardApp.git", "cards", null, (obj, res) => {
        try {
            var result = controller.configure_remote_and_sync.end(res);
            assert(service.apply_calls == 1);
            assert(service.last_project_id == "p42");
            assert(service.last_remote_url == "git@github.com:zeth/CardApp.git");
            assert(service.last_branch == "cards");
            assert(result.test_result != null);
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });
    assert(HolderLinuxTests.wait_for_condition(() => done));
}

private void test_configure_remote_and_sync_failure_propagates() {
    var service = new FakeGitSyncService();
    service.fail_apply = true;
    var controller = new HolderLinux.GitSyncController(service);
    var api = new HolderLinuxTests.MainControllerFakeApi();
    bool done = false;
    bool got_error = false;
    controller.configure_remote_and_sync.begin(api, "p42", "git@github.com:zeth/CardApp.git", "cards", null, (obj, res) => {
        try {
            controller.configure_remote_and_sync.end(res);
        } catch (Error e) {
            got_error = e.message.contains("apply failed");
        }
        done = true;
    });
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(got_error);
}

private void test_apply_project_git_remote_and_sync_builds_summary_and_toast() {
    var service = new FakeGitSyncService();
    service.apply_result = new HolderLinux.GitRemoteApplyResult(
        new HolderLinux.GitTestRemoteResult(
            "p1",
            "git@github.com:zeth/holder.git",
            "reachable",
            true,
            "ok"
        ),
        new HolderLinux.GitPushResult(
            "p1",
            "git@github.com:zeth/holder.git",
            "cards",
            "pushed",
            2,
            0,
            "",
            "",
            "none"
        )
    );

    var controller = new HolderLinux.GitSyncController(service);
    var api = new HolderLinuxTests.MainControllerFakeApi();
    var project = new HolderLinux.Project("p1", "Demo Project", "standard", "/tmp/demo", 1, 1);

    bool done = false;
    HolderLinux.GitSyncApplyFlowResult? out_result = null;
    controller.apply_project_git_remote_and_sync.begin(
        api,
        project,
        "git@github.com:zeth/holder.git",
        "cards",
        (obj, res) => {
            try {
                out_result = controller.apply_project_git_remote_and_sync.end(res);
            } catch (Error e) {
                assert_not_reached();
            }
            done = true;
        }
    );
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(out_result != null);
    assert(out_result.summary_text.contains("Project: Demo Project"));
    assert(out_result.summary_text.contains("Remote test: reachable (ok)"));
    assert(out_result.summary_text.contains("Push: pushed"));
    assert(out_result.summary_text.contains("Next action: none"));
    assert(out_result.toast_message == "Git remote configured.");
}

private void test_apply_project_git_remote_and_sync_handles_missing_results_without_toast() {
    var service = new FakeGitSyncService();
    service.apply_result = new HolderLinux.GitRemoteApplyResult(null, null);

    var controller = new HolderLinux.GitSyncController(service);
    var api = new HolderLinuxTests.MainControllerFakeApi();
    var project = new HolderLinux.Project("p1", "Demo Project", "standard", "/tmp/demo", 1, 1);

    bool done = false;
    HolderLinux.GitSyncApplyFlowResult? out_result = null;
    controller.apply_project_git_remote_and_sync.begin(
        api,
        project,
        "git@github.com:zeth/holder.git",
        "",
        (obj, res) => {
            try {
                out_result = controller.apply_project_git_remote_and_sync.end(res);
            } catch (Error e) {
                assert_not_reached();
            }
            done = true;
        }
    );
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(out_result != null);
    assert(!out_result.summary_text.contains("Branch:"));
    assert(out_result.summary_text.contains("Remote test: not run"));
    assert(out_result.summary_text.contains("Push: not run"));
    assert(out_result.toast_message == "");
}

private void test_apply_project_git_remote_and_sync_appends_push_error_and_commit_suffix() {
    var service = new FakeGitSyncService();
    service.apply_result = new HolderLinux.GitRemoteApplyResult(
        new HolderLinux.GitTestRemoteResult(
            "p1",
            "git@github.com:zeth/holder.git",
            "reachable",
            true,
            ""
        ),
        new HolderLinux.GitPushResult(
            "p1",
            "git@github.com:zeth/holder.git",
            "cards",
            "non_fast_forward",
            1,
            2,
            "abc123",
            "need pull",
            ""
        )
    );

    var controller = new HolderLinux.GitSyncController(service);
    var api = new HolderLinuxTests.MainControllerFakeApi();
    var project = new HolderLinux.Project("p1", "Demo Project", "standard", "/tmp/demo", 1, 1);

    string activity_message = "";
    controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
        activity_message = message;
    });

    bool done = false;
    HolderLinux.GitSyncApplyFlowResult? out_result = null;
    controller.apply_project_git_remote_and_sync.begin(
        api,
        project,
        "git@github.com:zeth/holder.git",
        "cards",
        (obj, res) => {
            try {
                out_result = controller.apply_project_git_remote_and_sync.end(res);
            } catch (Error e) {
                assert_not_reached();
            }
            done = true;
        }
    );
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(out_result != null);
    assert(out_result.summary_text.contains("Push: non_fast_forward (need pull)"));
    assert(activity_message.contains("Git push result: non_fast_forward [local_head_commit=abc123]"));
}

private void test_sync_now_flow_uses_forced_sync() {
    var controller = new HolderLinux.GitSyncController();
    var api = new HolderLinuxTests.MainControllerFakeApi();

    bool done = false;
    HolderLinux.GitSyncNowOutcome? outcome = null;
    controller.sync_now_flow.begin(api, "p1", (obj, res) => {
        try {
            outcome = controller.sync_now_flow.end(res);
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(outcome != null);
    assert(outcome.toast_message == "Project synced.");
    assert(outcome.pull_succeeded);
    assert(api.sync_project_git_calls == 1);
    assert(api.push_project_git_calls == 0);
    assert(api.last_git_project_id == "p1");
}

private void test_sync_now_flow_propagates_api_failure() {
    var controller = new HolderLinux.GitSyncController();
    var api = new HolderLinuxTests.MainControllerFakeApi();
    api.fail_sync_project_git = true;

    bool done = false;
    string? failure = null;
    controller.sync_now_flow.begin(api, "p1", (obj, res) => {
        try {
            controller.sync_now_flow.end(res);
        } catch (Error e) {
            failure = e.message;
        }
        done = true;
    });
    assert(HolderLinuxTests.wait_for_condition(() => done));
    assert(failure == "sync project git failed");
}

int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/git_sync_controller/keygen_passthrough",
                  test_keygen_passthrough);
    Test.add_func("/git_sync_controller/configure_remote_and_sync_passthrough",
                  test_configure_remote_and_sync_passthrough);
    Test.add_func("/git_sync_controller/configure_remote_and_sync_failure_propagates",
                  test_configure_remote_and_sync_failure_propagates);
    Test.add_func("/git_sync_controller/apply_project_git_remote_and_sync_builds_summary_and_toast",
                  test_apply_project_git_remote_and_sync_builds_summary_and_toast);
    Test.add_func("/git_sync_controller/apply_project_git_remote_and_sync_handles_missing_results_without_toast",
                  test_apply_project_git_remote_and_sync_handles_missing_results_without_toast);
    Test.add_func("/git_sync_controller/apply_project_git_remote_and_sync_appends_push_error_and_commit_suffix",
                  test_apply_project_git_remote_and_sync_appends_push_error_and_commit_suffix);
    Test.add_func("/git_sync_controller/sync_now_flow_uses_forced_sync",
                  test_sync_now_flow_uses_forced_sync);
    Test.add_func("/git_sync_controller/sync_now_flow_propagates_api_failure",
                  test_sync_now_flow_propagates_api_failure);

    return Test.run();
}
