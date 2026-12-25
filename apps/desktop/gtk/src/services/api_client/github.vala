namespace HolderLinux {

public class ApiClientGitHubEndpoints : Object {
    public static async GitHubAccountState get_account(ApiClient client) throws Error {
        return parse_account(data_of(yield client.request_json("GET", "/github/account", null, null)));
    }

    public static async void sign_out(ApiClient client) throws Error {
        yield client.request_json("DELETE", "/github/account", null, null);
    }

    public static async GitHubSignInState start_sign_in(ApiClient client) throws Error {
        return parse_sign_in(data_of(yield client.request_json("POST", "/github/sign-in", null, null)));
    }

    public static async GitHubSignInState get_sign_in(ApiClient client, string attempt_id) throws Error {
        return parse_sign_in(data_of(yield client.request_json("GET", sign_in_path(attempt_id), null, null)));
    }

    public static async GitHubSignInState cancel_sign_in(ApiClient client, string attempt_id) throws Error {
        return parse_sign_in(data_of(yield client.request_json("DELETE", sign_in_path(attempt_id), null, null)));
    }

    public static async GitHubProjectSharing get_sharing(ApiClient client, string project_id) throws Error {
        var data = data_of(yield client.request_json("GET", project_path(project_id), null, null));
        return new GitHubProjectSharing(
            ApiParsersCommon.string_member_or_empty(data, "repository"),
            ApiParsersCommon.string_member_or_empty(data, "access")
        );
    }

    public static async GitHubContributorList list_contributors(ApiClient client,
                                                                string project_id) throws Error {
        var data = data_of(yield client.request_json(
            "GET", project_path(project_id) + "/contributors", null, null));
        var result = new GitHubContributorList();
        foreach (var item in objects(data, "members")) {
            result.members.add(new GitHubContributor(
                item.get_int_member_with_default("account_id", 0),
                ApiParsersCommon.string_member_or_empty(item, "login"),
                item.get_boolean_member_with_default("owner", false)
            ));
        }
        foreach (var item in objects(data, "invitations")) {
            result.invitations.add(new GitHubInvitation(
                item.get_int_member_with_default("invitation_id", 0),
                ApiParsersCommon.string_member_or_empty(item, "login"),
                item.get_boolean_member_with_default("expired", false)
            ));
        }
        foreach (var item in objects(data, "devices_still_syncing")) {
            var account_id = item.get_int_member_with_default("account_id", 0);
            GitHubLeftoverPerson? known = null;
            foreach (var person in result.leftover) {
                if (person.account_id == account_id) known = person;
            }
            if (known != null) {
                ((!) known).devices++;
            } else {
                result.leftover.add(new GitHubLeftoverPerson(
                    account_id, ApiParsersCommon.string_member_or_empty(item, "login")));
            }
        }
        return result;
    }

    public static async GitHubInvitationResult invite(ApiClient client, string project_id,
                                                      string login) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("login");
        body.add_string_value(login);
        body.end_object();
        var data = data_of(yield client.request_json("POST", project_path(project_id) + "/invitations",
                                                     client.json_string_from_builder(body), null));
        var known = data.has_member("invitation_id") && !data.get_null_member("invitation_id");
        return new GitHubInvitationResult(ApiParsersCommon.string_member_or_empty(data, "outcome"),
                                          known ? data.get_int_member("invitation_id") : 0);
    }

    public static async GitHubSetupResult set_up_repository(ApiClient client, string project_id) throws Error {
        var data = data_of(yield client.request_json("POST", project_path(project_id) + "/repository", null, null));
        return new GitHubSetupResult(
            ApiParsersCommon.string_member_or_empty(data, "outcome"),
            ApiParsersCommon.string_member_or_empty(data, "repository"),
            ApiParsersCommon.string_member_or_empty(data, "url")
        );
    }

    public static async string write_share_file(ApiClient client, string project_id, string pin,
                                                int64 invitation_id) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("pin");
        body.add_string_value(pin);
        body.set_member_name("invitation_id");
        if (invitation_id != 0) {
            body.add_int_value(invitation_id);
        } else {
            body.add_null_value();
        }
        body.end_object();
        return ApiParsersCommon.string_member_or_empty(data_of(yield client.request_json(
            "POST", project_path(project_id) + "/share-file", client.json_string_from_builder(body), null)), "file");
    }

    public static async string join(ApiClient client, string project_id, string file) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("file");
        body.add_string_value(file);
        body.end_object();
        return outcome_of(yield client.request_json("POST", project_path(project_id) + "/join",
                                                    client.json_string_from_builder(body), null));
    }

    public static async string cancel_invitation(ApiClient client, string project_id,
                                                 GitHubInvitation invitation) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("login", invitation.login);
        return outcome_of(yield client.request_json(
            "DELETE",
            project_path(project_id) + "/invitations/" + invitation.invitation_id.to_string(),
            null, query));
    }

    public static async GitHubRemovalResult remove_contributor(ApiClient client, string project_id,
                                                               int64 account_id) throws Error {
        var data = data_of(yield client.request_json(
            "DELETE", project_path(project_id) + "/contributors/" + account_id.to_string(), null, null));
        int removed = 0;
        int left = 0;
        bool all_known = true;
        foreach (var device in objects(data, "devices")) {
            switch (ApiParsersCommon.string_member_or_empty(device, "outcome")) {
            case "removed":
                removed++;
                break;
            case "not_forgotten":
                // It can't sync any more, but the project still lists it.
                removed++;
                all_known = false;
                break;
            case "unsure":
                all_known = false;
                break;
            default:
                left++;
                break;
            }
        }
        return new GitHubRemovalResult(
            ApiParsersCommon.string_member_or_empty(data, "outcome"),
            data.get_boolean_member_with_default("account_gone", false),
            removed,
            left,
            all_known && !data.get_boolean_member_with_default("records_unread", false) &&
                ApiParsersCommon.string_member_or_empty(data, "problem") == ""
        );
    }

    private static string sign_in_path(string attempt_id) {
        return "/github/sign-in/" + Uri.escape_string(attempt_id);
    }

    private static string project_path(string project_id) {
        return "/projects/%s/github".printf(Uri.escape_string(project_id));
    }

    private static Json.Object data_of(Json.Object root) throws Error {
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) {
            throw new ApiError.PROTOCOL("Missing data for GitHub response");
        }
        return (!) data;
    }

    private static string outcome_of(Json.Object root) throws Error {
        return ApiParsersCommon.string_member_or_empty(data_of(root), "outcome");
    }

    private static Gee.ArrayList<Json.Object> objects(Json.Object data, string key) {
        var result = new Gee.ArrayList<Json.Object>();
        if (data.has_member(key)) {
            var items = data.get_array_member(key);
            for (uint i = 0; i < items.get_length(); i++) {
                result.add(items.get_object_element(i));
            }
        }
        return result;
    }

    private static GitHubAccountState parse_account(Json.Object data) {
        var account = ApiParsersCommon.object_member_or_null(data, "account");
        return new GitHubAccountState(
            account != null ? ApiParsersCommon.string_member_or_empty((!) account, "login") : "",
            data.get_boolean_member_with_default("needs_sign_in", false)
        );
    }

    private static GitHubSignInState parse_sign_in(Json.Object data) {
        return new GitHubSignInState(
            ApiParsersCommon.string_member_or_empty(data, "attempt_id"),
            ApiParsersCommon.string_member_or_empty(data, "status"),
            ApiParsersCommon.string_member_or_empty(data, "user_code"),
            ApiParsersCommon.string_member_or_empty(data, "verification_url"),
            ApiParsersCommon.string_member_or_empty(data, "message")
        );
    }
}

}
