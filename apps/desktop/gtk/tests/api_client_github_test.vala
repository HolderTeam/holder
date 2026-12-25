using GLib;

namespace HolderLinuxTests {

private const string REQUEST = "{\"public_key\":\"ssh-ed25519 AAAA\",\"device_name\":\"Bob's phone\",\"repository\":\"alice/notes\"}";

private class GitHubClientFixture : Object {
    public FakeApiHttpTransport transport = new FakeApiHttpTransport();
    public HolderLinux.ApiClient client;

    public GitHubClientFixture() {
        client = new HolderLinux.ApiClient("http://127.0.0.1:8080", "token", transport);
    }

    public void answer(string data, int status = 200) {
        transport.enqueue_read(status, "{\"ok\":true,\"data\":%s}".printf(data));
    }

    public void sent(string method, string path) {
        assert(transport.last_method == method);
        assert(transport.last_uri == "http://127.0.0.1:8080" + path);
    }
}

private void wait_until(ref bool done) {
    while (!done) MainContext.default().iteration(true);
}

private void test_account_and_sign_in() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"account\":{\"account_id\":1,\"login\":\"alice\"},\"needs_sign_in\":false}");
    f.client.get_github_account.begin((o, r) => {
        try {
            var account = f.client.get_github_account.end(r);
            assert(account.login == "alice" && account.signed_in);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/github/account");

    done = false;
    f.answer("{\"account\":null,\"needs_sign_in\":true}");
    f.client.get_github_account.begin((o, r) => {
        try {
            var account = f.client.get_github_account.end(r);
            assert(account.login == "" && !account.signed_in && account.needs_sign_in);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);

    done = false;
    f.answer("{\"attempt_id\":\"a 1\",\"status\":\"pending\",\"user_code\":\"WDJB-MJHT\"," +
             "\"verification_url\":\"https://github.com/login/device\",\"expires_at\":9,\"message\":null}");
    f.client.start_github_sign_in.begin((o, r) => {
        try {
            var attempt = f.client.start_github_sign_in.end(r);
            assert(attempt.status == "pending" && attempt.user_code == "WDJB-MJHT" && attempt.message == "");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/github/sign-in");

    done = false;
    f.answer("{\"attempt_id\":\"a 1\",\"status\":\"cancelled\",\"user_code\":null,\"verification_url\":\"\",\"expires_at\":9}");
    f.client.cancel_github_sign_in.begin("a 1", (o, r) => {
        try { assert(f.client.cancel_github_sign_in.end(r).status == "cancelled"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/github/sign-in/a%201");
}

private void test_people() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"members\":[{\"account_id\":1,\"login\":\"alice\",\"owner\":true}]," +
             "\"invitations\":[{\"invitation_id\":5,\"login\":\"carol\",\"expired\":true}]," +
             "\"devices_still_syncing\":[{\"deploy_key_id\":10,\"account_id\":2,\"login\":\"bob\",\"device_name\":null}]}");
    f.client.list_github_contributors.begin("p1", (o, r) => {
        try {
            var list = f.client.list_github_contributors.end(r);
            assert(list.members[0].owner && list.invitations[0].expired);
            assert(list.leftover[0].deploy_key_id == 10 && list.leftover[0].device_name == "");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p1/github/contributors");

    done = false;
    f.answer("{\"outcome\":\"invited\"}");
    f.client.invite_github_contributor.begin("p1", "carol", (o, r) => {
        try { assert(f.client.invite_github_contributor.end(r).outcome == "invited"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/invitations");

    done = false;
    f.answer("{\"outcome\":\"already_invited\",\"invitation_id\":40}");
    f.client.invite_github_contributor.begin("p1", "carol", (o, r) => {
        try { assert(f.client.invite_github_contributor.end(r).invitation_id == 40); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    done = false;
    f.answer("{\"outcome\":\"app_needed\",\"repository\":null,\"url\":\"https://github.com/x\"}");
    f.client.set_up_github_repository.begin("p1", (o, r) => {
        try {
            var setup = f.client.set_up_github_repository.end(r);
            assert(setup.outcome == "app_needed" && setup.repository == "" && setup.url == "https://github.com/x");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/repository");
    foreach (int64 id in new int64[] { 40, 0 }) {
        done = false;
        f.answer("{\"file\":\"the file\"}");
        f.client.write_github_share_file.begin("p1", "1234", id, (o, r) => {
            try { assert(f.client.write_github_share_file.end(r) == "the file"); } catch (Error e) { assert_not_reached(); }
            done = true;
        });
        wait_until(ref done);
        f.sent("POST", "/projects/p1/github/share-file");
    }
    done = false;
    f.answer("{\"outcome\":\"joined\"}");
    f.client.join_github_project.begin("p1", "the file", (o, r) => {
        try { assert(f.client.join_github_project.end(r) == "joined"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/join");

    done = false;
    f.answer("{\"outcome\":\"cancelled\"}");
    f.client.cancel_github_invitation.begin("p1", new HolderLinux.GitHubInvitation(5, "carol"), (o, r) => {
        try { assert(f.client.cancel_github_invitation.end(r) == "cancelled"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p1/github/invitations/5?login=carol");

    done = false;
    f.answer("{\"outcome\":\"removed\",\"account_gone\":false,\"records_unread\":false,\"problem\":null,\"devices\":[" +
             "{\"deploy_key_id\":1,\"outcome\":\"removed\"},{\"deploy_key_id\":2,\"outcome\":\"still_there\"}," +
             "{\"deploy_key_id\":3,\"outcome\":\"gone\"}]}");
    f.client.remove_github_contributor.begin("p1", 2, (o, r) => {
        try {
            var result = f.client.remove_github_contributor.end(r);
            assert(result.devices_removed == 2 && result.devices_left == 1 && result.devices_checked);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p1/github/contributors/2");

    done = false;
    f.answer("{\"deploy_key_id\":10,\"outcome\":\"kept\"}");
    f.client.remove_github_leftover_device.begin("p1", 10, (o, r) => {
        try { assert(f.client.remove_github_leftover_device.end(r) == "kept"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p1/github/devices/10?only_if_left_over=true");
}

private void test_devices() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"records_unread\":true,\"devices\":[{\"deploy_key_id\":10,\"title\":\"Holder key\"," +
             "\"key_fingerprint\":\"SHA256:x\",\"login\":\"bob\",\"device_name\":\"Phone\",\"added_at\":5}," +
             "{\"deploy_key_id\":11,\"title\":null,\"key_fingerprint\":null,\"login\":null," +
             "\"device_name\":null,\"added_at\":null}]}");
    f.client.list_github_devices.begin("p1", (o, r) => {
        try {
            var list = f.client.list_github_devices.end(r);
            assert(list.records_unread && list.devices.size == 2);
            var phone = list.devices[0];
            assert(phone.deploy_key_id == 10 && phone.title == "Holder key" && phone.key_fingerprint == "SHA256:x");
            assert(phone.login == "bob" && phone.device_name == "Phone" && phone.added_at == 5 && phone.can_sync);
            assert(!list.devices[1].can_sync && list.devices[1].added_at == 0);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p1/github/devices");

    done = false;
    f.answer("{\"deploy_key_id\":10,\"outcome\":\"removed\"}");
    f.client.remove_github_device.begin("p1", 10, (o, r) => {
        try { assert(f.client.remove_github_device.end(r) == "removed"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p1/github/devices/10");
}

private void test_a_sent_request() {
    var f = new GitHubClientFixture();
    bool done = false;
    HolderLinux.GitHubSentRequest? found = null;
    f.answer("{\"request\":" + REQUEST + ",\"key_fingerprint\":\"SHA256:x\"}");
    f.client.read_github_sent_request.begin("p1", "text", (o, r) => {
        try { found = f.client.read_github_sent_request.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/devices/read");
    assert(found.device_name == "Bob's phone" && found.key_fingerprint == "SHA256:x");

    done = false;
    f.answer("{\"outcome\":\"added\",\"decision\":\"approve\",\"login\":null,\"message\":null}");
    f.client.add_github_sent_device.begin("p1", (!) found, 2, (o, r) => {
        try { assert(f.client.add_github_sent_device.end(r).outcome == "added"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/devices");
    assert(HolderLinux.ApiClientGitHubEndpoints.sent_device_body(f.client, (!) found, 2) ==
        "{\"request\":" + REQUEST + ",\"account_id\":2}");
    assert(HolderLinux.ApiClientGitHubEndpoints.sent_device_body(f.client, (!) found, 0).has_suffix("\"account_id\":null}"));
}

private void test_this_devices_access() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"status\":\"not_asked\",\"issue_number\":null,\"key_fingerprint\":null}");
    f.client.get_github_device_access.begin("p1", (o, r) => {
        try {
            var access = f.client.get_github_device_access.end(r);
            assert(access.status == "not_asked" && access.issue_number == 0 && access.key_fingerprint == "");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p1/github/device-access");

    done = false;
    f.answer("{\"status\":\"waiting\",\"issue_number\":7,\"key_fingerprint\":\"SHA256:x\"}");
    f.client.request_github_device_access.begin("p1", (o, r) => {
        try {
            var access = f.client.request_github_device_access.end(r);
            assert(access.status == "waiting" && access.issue_number == 7 && access.key_fingerprint == "SHA256:x");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/device-access/request");

    done = false;
    f.answer("{\"file_name\":\"a.holder\",\"message\":\"m\",\"text\":\"please\"}");
    f.client.get_github_device_access_text.begin("p1", (o, r) => {
        try { assert(f.client.get_github_device_access_text.end(r) == "please"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/device-access/message");
}

private void test_device_requests_are_sent_back_as_shown() {
    var f = new GitHubClientFixture();
    bool done = false;
    HolderLinux.GitHubDeviceRequests? found = null;
    f.answer("{\"pending\":[{\"project_id\":\"p1\",\"repository\":\"alice/notes\",\"issue_number\":3," +
             "\"author\":{\"account_id\":2,\"login\":\"bob\"},\"request\":" + REQUEST + "," +
             "\"key_fingerprint\":\"SHA256:x\",\"has_access\":false}," +
             "{\"project_id\":\"p1\",\"repository\":\"alice/notes\",\"issue_number\":4," +
             "\"author\":{\"account_id\":2,\"login\":\"bob\"},\"request\":null,\"key_fingerprint\":null,\"has_access\":false}]," +
             "\"added\":[],\"removed\":[{\"project_id\":\"p1\",\"repository\":\"alice/notes\",\"login\":\"dave\",\"device_name\":null,\"removed_at\":5}],\"hidden\":[{\"project_id\":\"p2\",\"repository\":\"alice/other\"}]," +
             "\"checked_at\":null,\"problem\":\"github_offline\"}");
    f.client.check_github_device_requests.begin((o, r) => {
        try { found = f.client.check_github_device_requests.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/github/device-requests/check");
    assert(found.problem == "github_offline" && found.hidden_projects.contains("p2"));
    assert(found.removed[0].login == "dave" && found.removed[0].device_name == "" && found.removed[0].removed_at == 5);
    assert(found.pending[0].device_name == "Bob's phone" && found.pending[1].request == null);

    done = false;
    f.answer("{\"outcome\":\"added\",\"decision\":\"approve\",\"login\":\"bob\",\"message\":null}");
    f.client.approve_github_device_request.begin(found.pending[0], (o, r) => {
        try { assert(f.client.approve_github_device_request.end(r).outcome == "added"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/device-requests/3/approve");
    try {
        assert(HolderLinux.ApiClientGitHubEndpoints.approval_body(f.client, found.pending[0]) ==
            "{\"author_id\":2,\"request\":" + REQUEST + "}");
    } catch (Error e) { assert_not_reached(); }
    try {
        HolderLinux.ApiClientGitHubEndpoints.approval_body(f.client, found.pending[1]);
        assert_not_reached();
    } catch (Error e) {}

    done = false;
    f.answer("{\"outcome\":\"declined\"}");
    f.client.decline_github_device_request.begin(found.pending[1], (o, r) => {
        try { assert(f.client.decline_github_device_request.end(r) == "declined"); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p1/github/device-requests/4/decline");
    assert(HolderLinux.ApiClientGitHubEndpoints.decline_body(f.client, found.pending[1]) == "{\"request\":null}");
}

private void test_settings_and_errors() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"repository\":null,\"access\":null,\"automatic_approval\":false}");
    f.client.get_github_sharing.begin("p 1", (o, r) => {
        try {
            var sharing = f.client.get_github_sharing.end(r);
            assert(sharing.repository == "" && sharing.access == "" && !sharing.can_manage);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p%201/github");

    done = false;
    f.answer("{\"enabled\":true}");
    f.client.set_github_automatic_approval.begin("p1", true, (o, r) => {
        try { f.client.set_github_automatic_approval.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("PUT", "/projects/p1/github/automatic-approval");

    // A 503 that says what is wrong with GitHub isn't the backend being unavailable.
    done = false;
    var message = "";
    f.transport.enqueue_read(503, "{\"ok\":false,\"error\":{\"code\":\"github_offline\",\"message\":\"GitHub couldn't be reached.\"}}");
    f.client.get_github_sharing.begin("p1", (o, r) => {
        try { f.client.get_github_sharing.end(r); assert_not_reached(); } catch (Error e) { message = e.message; }
        done = true;
    });
    wait_until(ref done);
    assert(message == "GitHub couldn't be reached.");
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/api-client-github/account", test_account_and_sign_in);
    Test.add_func("/api-client-github/people", test_people);
    Test.add_func("/api-client-github/devices", test_devices);
    Test.add_func("/api-client-github/sent-request", test_a_sent_request);
    Test.add_func("/api-client-github/this-device", test_this_devices_access);
    Test.add_func("/api-client-github/device-requests", test_device_requests_are_sent_back_as_shown);
    Test.add_func("/api-client-github/settings-and-errors", test_settings_and_errors);
    return Test.run();
}

}
