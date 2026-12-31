using GLib;

namespace HolderLinuxTests {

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

private void test_devices_that_use_home() {
    var f = new GitHubClientFixture();
    var done = 0;
    const string BOTH = "[{\"device_id\":\"d 1\",\"name\":\"alice-laptop\",\"added_at\":5,\"joined_at\":6,\"ssh_key\":null," +
        "\"this_device\":true},{\"device_id\":\"d2\",\"name\":\"Pixel\",\"added_at\":7,\"joined_at\":null," +
        "\"ssh_key\":\"SHA256:abc\",\"this_device\":false}]";
    f.answer(BOTH);
    f.client.list_home_devices.begin((o, r) => {
        try {
            var devices = f.client.list_home_devices.end(r);
            assert(devices.size == 2);
            assert(devices[0].same_as(new HolderLinux.HomeDevice("d 1", "alice-laptop", 5, true, "", true)));
            assert(devices[1].same_as(new HolderLinux.HomeDevice("d2", "Pixel", 7, false, "SHA256:abc")));
        } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 1) MainContext.default().iteration(true);
    f.sent("GET", "/home/devices");

    f.answer("[]");
    f.client.remove_home_device.begin("d 1", (o, r) => {
        try { assert(f.client.remove_home_device.end(r).is_empty); } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 2) MainContext.default().iteration(true);
    f.sent("DELETE", "/home/devices/d%201");

    f.answer(BOTH);
    f.client.restore_home_device.begin("d 1", (o, r) => {
        try { assert(f.client.restore_home_device.end(r).size == 2); } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 3) MainContext.default().iteration(true);
    f.sent("POST", "/home/devices/d%201/restore");

    f.answer("null");
    f.client.list_home_devices.begin((o, r) => {
        try {
            f.client.list_home_devices.end(r);
            assert_not_reached();
        } catch (HolderLinux.ApiError.PROTOCOL e) {
            done++;
        } catch (Error e) { assert_not_reached(); }
    });
    while (done < 4) MainContext.default().iteration(true);
}

private void test_adding_a_device() {
    var f = new GitHubClientFixture();
    var done = 0;
    const string WAITING = "{\"invitation_id\":\"i 1\",\"status\":\"waiting_for_device\",\"code\":\"CODE\"," +
        "\"device_name\":null,\"wrong_number\":false,\"expires_at\":5,\"message\":null}";
    f.answer(WAITING);
    f.client.start_home_invitation.begin((o, r) => {
        try {
            var state = f.client.start_home_invitation.end(r);
            assert(state.invitation_id == "i 1" && state.status == "waiting_for_device" && state.code == "CODE");
            assert(state.device_name == "" && !state.wrong_number && state.message == "");
        } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 1) MainContext.default().iteration(true);
    f.sent("POST", "/home/invitations");

    f.answer("{\"invitation_id\":\"i 1\",\"status\":\"waiting_for_number\",\"device_name\":\"Pixel\"," +
             "\"wrong_number\":true,\"message\":\"no network\"}");
    f.client.get_home_invitation.begin("i 1", (o, r) => {
        try {
            var state = f.client.get_home_invitation.end(r);
            assert(state.device_name == "Pixel" && state.wrong_number && state.message == "no network");
        } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 2) MainContext.default().iteration(true);
    f.sent("GET", "/home/invitations/i%201");

    f.answer(WAITING);
    f.client.type_home_invitation_number.begin("i 1", "012345", (o, r) => {
        try { f.client.type_home_invitation_number.end(r); } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 3) MainContext.default().iteration(true);
    f.sent("POST", "/home/invitations/i%201/number");

    f.answer(WAITING);
    f.client.cancel_home_invitation.begin("i 1", (o, r) => {
        try { f.client.cancel_home_invitation.end(r); } catch (Error e) { assert_not_reached(); }
        done++;
    });
    while (done < 4) MainContext.default().iteration(true);
    f.sent("DELETE", "/home/invitations/i%201");

    f.answer("null");
    f.client.start_home_invitation.begin((o, r) => {
        try {
            f.client.start_home_invitation.end(r);
            assert_not_reached();
        } catch (Error e) { assert(e is HolderLinux.ApiError.PROTOCOL); }
        done++;
    });
    while (done < 5) MainContext.default().iteration(true);
}

private void test_missing_projects() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("[{\"project_id\":\"p 1\",\"name\":null,\"reason\":\"cannot_open\",\"can_be_opened\":false," +
             "\"error\":\"its record can't be read\"},{\"project_id\":\"p2\",\"name\":\"Garden\"," +
             "\"reason\":\"removed_here\",\"can_be_opened\":true,\"error\":null}]");
    f.client.list_missing_projects.begin(false, (o, r) => {
        try {
            var missing = f.client.list_missing_projects.end(r);
            assert(missing.size == 2);
            assert(missing[0].project_id == "p 1" && missing[0].name == "" && !missing[0].can_be_opened);
            assert(missing[0].error == "its record can't be read" && missing[0].needs_attention);
            assert(missing[1].name == "Garden" && missing[1].can_be_opened && missing[1].error == "");
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/missing-projects");

    done = false;
    f.answer("null");
    f.client.list_missing_projects.begin(true, (o, r) => {
        try {
            f.client.list_missing_projects.end(r);
            assert_not_reached();
        } catch (Error e) { assert(e is HolderLinux.ApiError.PROTOCOL); }
        done = true;
    });
    wait_until(ref done);

    done = false;
    f.answer("{}");
    f.client.open_missing_project.begin("p 1", (o, r) => {
        try { f.client.open_missing_project.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/missing-projects/p%201/open");

    done = false;
    f.answer("{}");
    f.client.remove_missing_project.begin("p 1", (o, r) => {
        try { f.client.remove_missing_project.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/missing-projects/p%201/remove");

    done = false;
    f.answer("{}");
    f.client.use_project_as_home.begin("p 1", (o, r) => {
        try { f.client.use_project_as_home.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("POST", "/projects/p%201/use-as-home");

    done = false;
    f.answer("{}");
    f.client.remove_project_from_device.begin("p 1", (o, r) => {
        try { f.client.remove_project_from_device.end(r); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p%201");
}

private void test_project_settings() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"card_titles_in_git_history\":true}");
    f.client.get_card_titles_in_git_history.begin("p 1", (o, r) => {
        try { assert(f.client.get_card_titles_in_git_history.end(r)); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p%201/settings");

    done = false;
    f.answer("{\"card_titles_in_git_history\":false}");
    f.client.set_card_titles_in_git_history.begin("p 1", false, (o, r) => {
        try { assert(!f.client.set_card_titles_in_git_history.end(r)); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("PATCH", "/projects/p%201/settings");

    done = false;
    f.answer("null");
    f.client.get_card_titles_in_git_history.begin("p 1", (o, r) => {
        try {
            f.client.get_card_titles_in_git_history.end(r);
            assert_not_reached();
        } catch (Error e) { assert(e is HolderLinux.ApiError.PROTOCOL); }
        done = true;
    });
    wait_until(ref done);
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
             "\"devices_still_syncing\":[{\"deploy_key_id\":10,\"account_id\":2,\"login\":\"bob\",\"device_name\":null}," +
             "{\"deploy_key_id\":11,\"account_id\":2,\"login\":\"bob\",\"device_name\":\"Phone\"}," +
             "{\"deploy_key_id\":12,\"account_id\":3,\"login\":\"dave\",\"device_name\":null}]}");
    f.client.list_github_contributors.begin("p1", (o, r) => {
        try {
            var list = f.client.list_github_contributors.end(r);
            assert(list.members[0].owner && list.invitations[0].expired);
            assert(list.leftover.size == 2 && list.leftover[1].devices == 1);
            assert(list.leftover[0].account_id == 2 && list.leftover[0].login == "bob" && list.leftover[0].devices == 2);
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
             "{\"deploy_key_id\":3,\"outcome\":\"removed\"}]}");
    f.client.remove_github_contributor.begin("p1", 2, (o, r) => {
        try {
            var result = f.client.remove_github_contributor.end(r);
            assert(result.devices_removed == 2 && result.devices_left == 1 && result.devices_checked);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("DELETE", "/projects/p1/github/contributors/2");
}

private void test_settings_and_errors() {
    var f = new GitHubClientFixture();
    bool done = false;
    f.answer("{\"repository\":null,\"access\":null}");
    f.client.get_github_sharing.begin("p 1", (o, r) => {
        try {
            var sharing = f.client.get_github_sharing.end(r);
            assert(sharing.repository == "" && sharing.access == "" && !sharing.can_manage);
        } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    wait_until(ref done);
    f.sent("GET", "/projects/p%201/github");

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
    Test.add_func("/api-client-github/missing_projects", test_missing_projects);
    Test.add_func("/api-client-github/adding_a_device", test_adding_a_device);
    Test.add_func("/api-client-github/home-devices", test_devices_that_use_home);
    Test.add_func("/api-client-github/project_settings", test_project_settings);
    Test.add_func("/api-client-github/people", test_people);
    Test.add_func("/api-client-github/settings-and-errors", test_settings_and_errors);
    return Test.run();
}

}
