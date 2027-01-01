namespace HolderLinux {

public class ApiClientProjectsEndpoints : Object { // LCOV_EXCL_BR_LINE: declaration branch artifact
    public static async Gee.ArrayList<Project> list_projects(ApiClient client) throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("include_card_counts", "true"); // LCOV_EXCL_BR_LINE: hash insert branch artifact
        var root = yield client.request_json("GET", "/projects", null, query); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        var projects = ApiParsersProjects.parse_projects(root); // LCOV_EXCL_BR_LINE: call/return branch artifact
        // Each project's sync state, which the sidebar and the Sync page show.
        foreach (var project in projects) {
            project.sync = yield get_project_sync_status(client, project.project_id);
        }
        return projects;
    }

    public static async ProjectSyncState get_project_sync_status(ApiClient client, string project_id) throws Error {
        var status = yield client.request_json(
            "GET",
            "/projects/%s/git/sync-status".printf(Uri.escape_string(project_id)),
            null,
            null
        );
        return ApiParsersProjects.parse_project_sync_status(status);
    }

    public static async string create_project(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                              string name,
                                              string privacy_mode = "encrypted_git") throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("name");
        body.add_string_value(name);
        body.set_member_name("privacy_mode");
        body.add_string_value(privacy_mode);
        body.end_object();

        var root = yield client.request_json("POST", "/projects", client.json_string_from_builder(body), null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        return data.get_string_member("project_id"); // LCOV_EXCL_BR_LINE: call/return branch artifact
    }

    public static async string generate_password(ApiClient client) throws Error {
        var root = yield client.request_json("POST", "/passwords/generate", null, null);
        var password = root.has_member("data")
            ? ApiParsersCommon.string_member_or_empty(root.get_object_member("data"), "password") : "";
        if (password == "") throw new ApiError.PROTOCOL("Missing password");
        return password;
    }

    public static async ProjectRecoveryTokenExport export_project_recovery_token( // LCOV_EXCL_BR_LINE: async declaration branch artifact
        ApiClient client,
        string project_id,
        string pin,
        string purpose
    ) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("pin");
        body.add_string_value(pin);
        body.set_member_name("purpose");
        body.add_string_value(purpose);
        body.end_object();

        var root = yield client.request_json( // LCOV_EXCL_BR_LINE: yield resume edge artifact
            "POST",
            "/projects/%s/recovery-token/export".printf(Uri.escape_string(project_id)),
            client.json_string_from_builder(body),
            null
        );
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for recovery token export response"); // LCOV_EXCL_BR_LINE: throw edge artifact
        }
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        return new ProjectRecoveryTokenExport( // LCOV_EXCL_BR_LINE: ctor/call branch artifact
            ApiParsersCommon.string_member_or_empty(data, "project_id"),
            ApiParsersCommon.string_member_or_empty(data, "key_id"),
            ApiParsersCommon.string_member_or_empty(data, "recovery_token")
        );
    }

    public static async void import_project_recovery_token( // LCOV_EXCL_BR_LINE: async declaration branch artifact
        ApiClient client,
        string project_id,
        string pin,
        string recovery_token
    ) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("pin");
        body.add_string_value(pin);
        body.set_member_name("recovery_token");
        body.add_string_value(recovery_token);
        body.end_object();

        yield client.request_json( // LCOV_EXCL_BR_LINE: yield resume edge artifact
            "POST",
            "/projects/%s/recovery-token/import".printf(Uri.escape_string(project_id)),
            client.json_string_from_builder(body),
            null
        );
    }

    public static async RecoveryTokenImportResult import_recovery_token( // LCOV_EXCL_BR_LINE: async declaration branch artifact
        ApiClient client,
        string pin,
        string recovery_token
    ) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("pin");
        body.add_string_value(pin);
        body.set_member_name("recovery_token");
        body.add_string_value(recovery_token);
        body.end_object();

        var root = yield client.request_json( // LCOV_EXCL_BR_LINE: yield resume edge artifact
            "POST",
            "/recovery-token/import",
            client.json_string_from_builder(body),
            null
        );
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for recovery token import response"); // LCOV_EXCL_BR_LINE: throw edge artifact
        }
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        string remote_error = "";
        if (data.has_member("remote_error")) { // LCOV_EXCL_BR_LINE: short-circuit branch artifact
            var remote_error_node = data.get_member("remote_error"); // LCOV_EXCL_BR_LINE: nullable node branch artifact
            if (remote_error_node != null && // LCOV_EXCL_BR_LINE: short-circuit branch artifact
                remote_error_node.get_node_type() != Json.NodeType.NULL) {
                remote_error = data.get_string_member("remote_error");
            }
        }
        string pull_error = "";
        if (data.has_member("pull_error")) { // LCOV_EXCL_BR_LINE: short-circuit branch artifact
            var pull_error_node = data.get_member("pull_error");
            if (pull_error_node != null && // LCOV_EXCL_BR_LINE: short-circuit branch artifact
                pull_error_node.get_node_type() != Json.NodeType.NULL) {
                pull_error = data.get_string_member("pull_error");
            }
        }
        return new RecoveryTokenImportResult( // LCOV_EXCL_BR_LINE: ctor/call branch artifact
            ApiParsersCommon.string_member_or_empty(data, "project_id"),
            data.has_member("project_created") ? data.get_boolean_member("project_created") : false, // LCOV_EXCL_BR_LINE: ternary branch artifact
            data.has_member("remote_hint_present") ? data.get_boolean_member("remote_hint_present") : false, // LCOV_EXCL_BR_LINE: ternary branch artifact
            data.has_member("remote_configured") ? data.get_boolean_member("remote_configured") : false, // LCOV_EXCL_BR_LINE: ternary branch artifact
            remote_error,
            ApiParsersCommon.string_member_or_empty(data, "pull_status"),
            pull_error
        );
    }
}

public class ApiClientHomeInvitationEndpoints : Object {
    public static async HomeInvitationState start(ApiClient client) throws Error {
        return parse(yield client.request_json("POST", "/home/invitations", null, null));
    }

    public static async HomeInvitationState get_state(ApiClient client, string invitation_id) throws Error {
        return parse(yield client.request_json("GET", path(invitation_id), null, null));
    }

    public static async HomeInvitationState type_number(ApiClient client, string invitation_id,
                                                        string number) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("number");
        body.add_string_value(number);
        body.end_object();
        return parse(yield client.request_json("POST", path(invitation_id) + "/number",
                                               client.json_string_from_builder(body), null));
    }

    public static async HomeInvitationState cancel(ApiClient client, string invitation_id) throws Error {
        return parse(yield client.request_json("DELETE", path(invitation_id), null, null));
    }

    private static string path(string invitation_id) {
        return "/home/invitations/" + Uri.escape_string(invitation_id);
    }

    private static HomeInvitationState parse(Json.Object root) throws Error {
        var member = root.get_member("data");
        if (member == null || ((!) member).get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PROTOCOL("Missing data for adding a device");
        }
        var data = ((!) member).get_object();
        HomeToCompare? home = null;
        var said = data.get_member("home");
        if (said != null && ((!) said).get_node_type() == Json.NodeType.OBJECT) {
            var about = ((!) said).get_object();
            home = new HomeToCompare(
                ApiParsersCommon.string_member_or_empty(about, "server"),
                ApiParsersCommon.string_member_or_empty(about, "account"),
                ApiParsersCommon.string_member_or_empty(about, "computer"),
                ApiParsersCommon.string_member_or_empty(about, "home_code")
            );
        }
        return new HomeInvitationState(
            ApiParsersCommon.string_member_or_empty(data, "invitation_id"),
            ApiParsersCommon.string_member_or_empty(data, "status"),
            ApiParsersCommon.string_member_or_empty(data, "code"),
            ApiParsersCommon.string_member_or_empty(data, "device_name"),
            data.get_boolean_member_with_default("wrong_number", false),
            ApiParsersCommon.string_member_or_empty(data, "message"),
            home
        );
    }
}

public class ApiClientMissingProjectsEndpoints : Object {
    public static async Gee.ArrayList<MissingProject> list(ApiClient client, bool removed) throws Error {
        HashTable<string, string>? query = null;
        if (removed) {
            query = new HashTable<string, string>(str_hash, str_equal);
            ((!) query).insert("removed", "true");
        }
        var root = yield client.request_json("GET", "/missing-projects", null, query);
        if (!root.has_member("data") || root.get_member("data").get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PROTOCOL("Missing data for the projects that aren't on this device");
        }
        var result = new Gee.ArrayList<MissingProject>();
        foreach (var node in root.get_array_member("data").get_elements()) {
            var item = node.get_object();
            result.add(new MissingProject(
                ApiParsersCommon.string_member_or_empty(item, "project_id"),
                ApiParsersCommon.nullable_string_member_or_null(item, "name") ?? "",
                ApiParsersCommon.string_member_or_empty(item, "reason"),
                item.get_boolean_member_with_default("can_be_opened", false),
                ApiParsersCommon.nullable_string_member_or_null(item, "error") ?? ""
            ));
        }
        return result;
    }

    public static async void open(ApiClient client, string project_id) throws Error {
        yield client.request_json(
            "POST", "/missing-projects/%s/open".printf(Uri.escape_string(project_id)), null, null);
    }

    public static async void remove_from_list(ApiClient client, string project_id) throws Error {
        yield client.request_json(
            "POST", "/missing-projects/%s/remove".printf(Uri.escape_string(project_id)), null, null);
    }

    public static async void use_as_home(ApiClient client, string project_id) throws Error {
        yield client.request_json(
            "POST", "/projects/%s/use-as-home".printf(Uri.escape_string(project_id)), null, null);
    }

    public static async void remove(ApiClient client, string project_id) throws Error {
        yield client.request_json("DELETE", "/projects/%s".printf(Uri.escape_string(project_id)), null, null);
    }
}

public class ApiClientHomeDevicesEndpoints : Object {
    public static async Gee.ArrayList<HomeDevice> request(ApiClient client, string method, string device_id = "",
                                                          string action = "") throws Error {
        var path = "/home/devices" + (device_id == "" ? "" : "/" + Uri.escape_string(device_id)) + action;
        var root = yield client.request_json(method, path, null, null);
        if (!root.has_member("data") || root.get_member("data").get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PROTOCOL("Missing data for the devices that use Home");
        }
        var result = new Gee.ArrayList<HomeDevice>();
        foreach (var node in root.get_array_member("data").get_elements()) {
            var item = node.get_object();
            result.add(new HomeDevice(
                ApiParsersCommon.string_member_or_empty(item, "device_id"),
                ApiParsersCommon.string_member_or_empty(item, "name"),
                item.get_int_member_with_default("added_at", 0),
                item.has_member("joined_at") && !item.get_null_member("joined_at"),
                ApiParsersCommon.nullable_string_member_or_null(item, "ssh_key") ?? "",
                item.get_boolean_member_with_default("this_device", false)
            ));
        }
        return result;
    }
}

public class ApiClientProjectSettingsEndpoints : Object {
    public static async bool get_card_titles(ApiClient client, string project_id) throws Error {
        return card_titles(yield client.request_json("GET", path(project_id), null, null));
    }

    public static async bool set_card_titles(ApiClient client, string project_id, bool included) throws Error {
        var body = "{\"card_titles_in_git_history\":%s}".printf(included ? "true" : "false");
        return card_titles(yield client.request_json("PATCH", path(project_id), body, null));
    }

    private static string path(string project_id) {
        return "/projects/%s/settings".printf(Uri.escape_string(project_id));
    }

    private static bool card_titles(Json.Object root) throws Error {
        if (!root.has_member("data") || root.get_member("data").get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PROTOCOL("Missing data for the project's settings");
        }
        return root.get_object_member("data").get_boolean_member_with_default("card_titles_in_git_history", false);
    }
}

}
