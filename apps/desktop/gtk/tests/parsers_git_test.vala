using GLib;

namespace HolderLinuxTests {

private Json.Object parse_json_object(string payload) {
    var parser = new Json.Parser();
    try {
        parser.load_from_data(payload, -1);
    } catch (Error e) {
        assert_not_reached();
    }
    return parser.get_root().get_object();
}

private void test_parse_git_test_remote_result_full_and_defaults() {
    var full = parse_json_object(
        "{\"project_id\":\"p1\",\"remote_url\":\"git@example/repo.git\",\"status\":\"ok\",\"remote_has_head\":true,\"error_message\":null,\"server\":{\"key\":\"ssh-ed25519 AAAA\",\"trusted_elsewhere\":true}}"
    );
    var full_result = HolderLinux.ApiParsersGit.parse_git_test_remote_result(full);
    assert(full_result.project_id == "p1");
    assert(full_result.remote_url == "git@example/repo.git");
    assert(full_result.status == "ok");
    assert(full_result.remote_has_head);
    assert(full_result.error_message == "");
    assert(full_result.trusted_elsewhere && full_result.server_key == "ssh-ed25519 AAAA");

    var defaults = parse_json_object("{\"project_id\":\"p2\"}");
    var defaults_result = HolderLinux.ApiParsersGit.parse_git_test_remote_result(defaults);
    assert(defaults_result.project_id == "p2");
    assert(defaults_result.remote_url == "");
    assert(defaults_result.status == "");
    assert(!defaults_result.remote_has_head);
    assert(!defaults_result.trusted_elsewhere && defaults_result.server_key == "");
    assert(defaults_result.error_message == "");
}

private void test_parse_git_push_result_full_and_defaults() {
    var full = parse_json_object(
        "{\"project_id\":\"p1\",\"remote_url\":\"git@example/repo.git\",\"status\":\"failed\",\"push\":{\"attempted\":true,\"status\":\"auth_failed\",\"ahead_count\":3,\"behind_count\":1,\"local_head_commit\":\"abc\",\"error_message\":\"denied\"}}"
    );
    var full_result = HolderLinux.ApiParsersGit.parse_git_push_result(full, "main");
    assert(full_result.project_id == "p1");
    assert(full_result.remote_url == "git@example/repo.git");
    assert(full_result.branch == "main");
    assert(full_result.status == "auth_failed");
    assert(full_result.ahead_count == 3);
    assert(full_result.behind_count == 1);
    assert(full_result.local_head_commit == "abc");
    assert(full_result.error_message == "denied");
    assert(full_result.next_action == "fix_auth_then_retry");

    var defaults = parse_json_object("{\"project_id\":\"p2\"}");
    var defaults_result = HolderLinux.ApiParsersGit.parse_git_push_result(defaults);
    assert(defaults_result.project_id == "p2");
    assert(defaults_result.ahead_count == 0);
    assert(defaults_result.behind_count == 0);
    assert(defaults_result.remote_url == "");
    assert(defaults_result.branch == "");
    assert(defaults_result.status == "");
    assert(defaults_result.error_message == "");
    assert(defaults_result.next_action == "");
}

private void test_parse_git_push_result_maps_failure_statuses_to_next_actions() {
    string[] statuses = {
        "non_fast_forward", "auth_failed", "not_found", "network_error", "unknown_error",
        "pushed", "up_to_date", "future-status"
    };
    string[] actions = {
        "pull_then_retry", "fix_auth_then_retry", "fix_remote_url_then_retry", "retry", "retry",
        "", "", ""
    };
    for (int i = 0; i < statuses.length; i++) {
        var phase = new Json.Object();
        phase.set_string_member("status", statuses[i]);
        var data = new Json.Object();
        data.set_object_member("push", phase);
        var result = HolderLinux.ApiParsersGit.parse_git_push_result(data);
        assert(result.status == statuses[i]);
        assert(result.next_action == actions[i]);
    }
}

public static int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/parsers/git/test-remote-full-and-defaults", test_parse_git_test_remote_result_full_and_defaults);
    Test.add_func("/parsers/git/push-result-full-and-defaults", test_parse_git_push_result_full_and_defaults);
    Test.add_func("/parsers/git/push-failure-next-actions", test_parse_git_push_result_maps_failure_statuses_to_next_actions);

    return Test.run();
}

}
