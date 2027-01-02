namespace HolderLinux {

public class ApiClientAiEndpoints : Object { // LCOV_EXCL_BR_LINE: declaration branch artifact
    public static async AiCapabilitiesInfo get_ai_capabilities(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                               string? runner_id = null) throws Error {
        HashTable<string, string>? query = null;
        if (runner_id != null && runner_id.length > 0) {
            query = new HashTable<string, string>(str_hash, str_equal); // LCOV_EXCL_BR_LINE: allocator edge artifact
            query.insert("runner_id", runner_id);
        }
        var root = yield client.request_json("GET", "/ai/capabilities", null, query); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_capabilities(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async AiStatusInfo get_ai_status(ApiClient client) throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var root = yield client.request_json("GET", "/ai/status", null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_status(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async string start_ai_runner_pull(ApiClient client,
                                                    string model_tag,
                                                    string? runner_id = null) throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("model");
        body.add_string_value(model_tag);
        if (runner_id != null && runner_id.length > 0) {
            body.set_member_name("runner_id");
            body.add_string_value(runner_id);
        }
        body.end_object();

        var root = yield client.request_json("POST", "/ai/runner/pull", client.json_string_from_builder(body), null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for runner pull response"); // LCOV_EXCL_BR_LINE: throw edge artifact
        }
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        return data.has_member("job_id") ? data.get_string_member("job_id") : ""; // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async Gee.ArrayList<AiRunnerInfo> list_ai_runners(ApiClient client) throws Error {
        var root = yield client.request_json("GET", "/ai/runners", null, null);
        return ApiParsersAi.parse_ai_runners(root);
    }

    public static async AiRunnerInfo create_ai_runner(ApiClient client,
                                                      string name,
                                                      string base_url,
                                                      bool enabled = true) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("name");
        body.add_string_value(name);
        body.set_member_name("kind");
        body.add_string_value("ollama");
        body.set_member_name("base_url");
        body.add_string_value(base_url);
        body.set_member_name("enabled");
        body.add_boolean_value(enabled);
        body.end_object();

        var root = yield client.request_json("POST", "/ai/runners", client.json_string_from_builder(body), null);
        return ApiParsersAi.parse_ai_runner_detail(root);
    }

    public static async AiRunnerInfo update_ai_runner(ApiClient client,
                                                      string runner_id,
                                                      string? name = null,
                                                      string? base_url = null,
                                                      bool? enabled = null) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        if (name != null) {
            body.set_member_name("name");
            body.add_string_value(name);
        }
        if (base_url != null) {
            body.set_member_name("base_url");
            body.add_string_value(base_url);
        }
        if (enabled != null) {
            body.set_member_name("enabled");
            body.add_boolean_value(enabled);
        }
        body.end_object();

        var root = yield client.request_json(
            "PATCH",
            "/ai/runners/" + Uri.escape_string(runner_id, null, false),
            client.json_string_from_builder(body),
            null
        );
        return ApiParsersAi.parse_ai_runner_detail(root);
    }

    public static async void delete_ai_runner(ApiClient client, string runner_id) throws Error {
        yield client.request_json(
            "DELETE",
            "/ai/runners/" + Uri.escape_string(runner_id, null, false),
            null,
            null
        );
    }

    public static async Gee.ArrayList<AiThreadSummary> list_ai_threads(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                                        string project_id) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("project_id", project_id);
        var root = yield client.request_json("GET", "/ai/threads", null, query); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_threads(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    // A chat's AI cards, oldest first, each as its prompt and then its reply.
    public static async Gee.ArrayList<AiMessage> list_ai_messages(ApiClient client,
                                                                  string project_id,
                                                                  string thread_id) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("parent", thread_id);
        query.insert("card_type", "ai");
        query.insert("include_content", "true");
        query.insert("order", "sort_key_asc");
        var path = "/projects/%s/cards".printf(Uri.escape_string(project_id));
        var messages = new Gee.ArrayList<AiMessage>();
        do {
            var root = yield client.request_json("GET", path, null, query);
            messages.add_all(ApiParsersAi.parse_ai_messages(root, thread_id));
            var cursor = ApiParsersCommon.nullable_string_member_or_null(
                root.get_object_member("data"), "next_cursor"
            );
            if (cursor == null) break;
            query.insert("cursor", (!) cursor);
        } while (true);
        return messages;
    }

    public static async string create_ai_thread(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                string project_id,
                                                string title) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id");
        body.add_string_value(project_id);
        body.set_member_name("title");
        body.add_string_value(title);
        body.end_object();
        var root = yield client.request_json("POST", "/ai/threads", client.json_string_from_builder(body), null, project_id); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for ai thread create response"); // LCOV_EXCL_BR_LINE: throw edge artifact
        }
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        return ApiParsersCommon.string_member_or_empty(data, "thread_id"); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async Gee.ArrayList<AiCatalogProvider> list_ai_provider_catalog(ApiClient client) // LCOV_EXCL_BR_LINE: async declaration branch artifact
        throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var root = yield client.request_json_unwrapped("GET", "/ai_catalog.json", null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_provider_catalog(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async Gee.ArrayList<AiRuntimeProvider> list_ai_runtime_providers(ApiClient client) // LCOV_EXCL_BR_LINE: async declaration branch artifact
        throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var root = yield client.request_json("GET", "/ai/providers/catalog", null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_runtime_providers(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async AiLocalModelConfigInfo get_ai_local_model_config(ApiClient client) throws Error {
        var root = yield client.request_json("GET", "/ai/local-models/config", null, null);
        return ApiParsersAi.parse_ai_local_model_config(root);
    }

    public static async AiLocalModelConfigInfo set_ai_local_model_config(ApiClient client,
                                                                         string? fast_model,
                                                                         string? strong_model,
                                                                         string? deep_model) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("fast_model");
        if (fast_model != null && fast_model.length > 0) {
            body.add_string_value(fast_model);
        } else {
            body.add_null_value();
        }
        body.set_member_name("strong_model");
        if (strong_model != null && strong_model.length > 0) {
            body.add_string_value(strong_model);
        } else {
            body.add_null_value();
        }
        body.set_member_name("deep_model");
        if (deep_model != null && deep_model.length > 0) {
            body.add_string_value(deep_model);
        } else {
            body.add_null_value();
        }
        body.end_object();

        var root = yield client.request_json("PUT",
                                             "/ai/local-models/config",
                                             client.json_string_from_builder(body),
                                             null);
        return ApiParsersAi.parse_ai_local_model_config(root);
    }

    public static async Gee.ArrayList<AiProviderAccount> list_provider_accounts(ApiClient client,
                                                                                 string provider) throws Error {
        var root = yield client.request_json("GET", provider_session_path(provider) + "/accounts", null, null);
        return parse_provider_accounts(root, "data");
    }

    public static async AiProviderSignIn start_provider_sign_in(ApiClient client, string provider,
                                                                string? account, string? mode) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        if (account != null) query.insert("account", account);
        if (mode != null) query.insert("mode", mode);
        var root = yield client.request_json("POST", provider_session_path(provider) + "/sign-in", null, query);
        return parse_provider_sign_in(root);
    }

    public static async AiProviderSignIn get_provider_sign_in(ApiClient client, string provider,
                                                              string attempt) throws Error {
        var path = "%s/sign-in/%s".printf(provider_session_path(provider), Uri.escape_string(attempt));
        return parse_provider_sign_in(yield client.request_json("GET", path, null, null));
    }

    public static async AiProviderSignIn cancel_provider_sign_in(ApiClient client, string provider,
                                                                 string attempt) throws Error {
        var path = "%s/sign-in/%s".printf(provider_session_path(provider), Uri.escape_string(attempt));
        return parse_provider_sign_in(yield client.request_json("DELETE", path, null, null));
    }

    public static async Gee.ArrayList<AiProviderAccount> select_provider_account(ApiClient client,
                                                                                  string provider,
                                                                                  string account) throws Error {
        var path = "%s/accounts/%s/active".printf(provider_session_path(provider), Uri.escape_string(account));
        var root = yield client.request_json("PUT", path, null, null);
        return parse_provider_accounts(root, "data");
    }

    public static async AiProviderDisconnect disconnect_provider_account(ApiClient client,
                                                                          string provider,
                                                                          string account) throws Error {
        var path = "%s/accounts/%s".printf(provider_session_path(provider), Uri.escape_string(account));
        var root = yield client.request_json("DELETE", path, null, null);
        var data = provider_session_data(root);
        return new AiProviderDisconnect(parse_provider_accounts(data, "accounts"),
                                        data.get_boolean_member_with_default("revocation_confirmed", false));
    }

    public static async Gee.ArrayList<string> list_provider_plan_models(ApiClient client,
                                                                         string provider) throws Error {
        var root = yield client.request_json("GET", provider_session_path(provider) + "/plan/models", null, null);
        var node = root.get_member("data");
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PROTOCOL("Missing provider plan models.");
        var models = new Gee.ArrayList<string>();
        foreach (var item in node.get_array().get_elements()) {
            if (item.get_node_type() != Json.NodeType.OBJECT)
                throw new ApiError.PROTOCOL("Invalid provider plan model.");
            var id = item.get_object().get_string_member_with_default("id", "");
            if (id != "") models.add(id);
        }
        return models;
    }

    private static string provider_session_path(string provider) {
        return "/ai/providers/" + Uri.escape_string(provider);
    }

    private static Json.Object provider_session_data(Json.Object root) throws Error {
        var node = root.get_member("data");
        if (node == null || node.get_node_type() != Json.NodeType.OBJECT)
            throw new ApiError.PROTOCOL("Missing provider sign-in data.");
        return node.get_object();
    }

    private static AiProviderSignIn parse_provider_sign_in(Json.Object root) throws Error {
        var data = provider_session_data(root);
        var id = data.get_string_member_with_default("id", "");
        var status = data.get_string_member_with_default("status", "");
        if (id == "" || status == "") throw new ApiError.PROTOCOL("Incomplete provider sign-in status.");
        return new AiProviderSignIn(
            id, status,
            data.get_string_member_with_default("authorization_url", ""),
            data.get_string_member_with_default("message", "")
        );
    }

    private static Gee.ArrayList<AiProviderAccount> parse_provider_accounts(Json.Object root,
                                                                           string member) throws Error {
        var node = root.get_member(member);
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PROTOCOL("Missing provider accounts.");
        var accounts = new Gee.ArrayList<AiProviderAccount>();
        foreach (var item in node.get_array().get_elements()) {
            if (item.get_node_type() != Json.NodeType.OBJECT)
                throw new ApiError.PROTOCOL("Invalid provider account.");
            var account = item.get_object();
            var id = account.get_string_member_with_default("id", "");
            if (id == "") throw new ApiError.PROTOCOL("Missing provider account ID.");
            accounts.add(new AiProviderAccount(
                id,
                account.get_string_member_with_default("email", ""),
                account.get_boolean_member_with_default("active", false),
                account.get_boolean_member_with_default("allows_plan_use", false),
                account.get_boolean_member_with_default("needs_sign_in", false)
            ));
        }
        return accounts;
    }

    public static async Gee.ArrayList<AiProviderCredentialState> list_ai_provider_credentials(ApiClient client) // LCOV_EXCL_BR_LINE: async declaration branch artifact
        throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var root = yield client.request_json("GET", "/ai/providers/credentials", null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_provider_credentials(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async Gee.ArrayList<AiProviderSettingState> list_ai_provider_settings(ApiClient client) // LCOV_EXCL_BR_LINE: async declaration branch artifact
        throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        var root = yield client.request_json("GET", "/ai/providers/settings", null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        return ApiParsersAi.parse_ai_provider_settings(root); // LCOV_EXCL_BR_LINE: return edge artifact
    }

    public static async void upsert_ai_provider_credential(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                           string provider,
                                                           string api_key) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("provider");
        body.add_string_value(provider);
        body.set_member_name("api_key");
        body.add_string_value(api_key);
        body.end_object();
        yield client.request_json("PUT",
                                  "/ai/providers/credentials",
                                  client.json_string_from_builder(body),
                                  null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
    }

    public static async void delete_ai_provider_credential(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                           string provider) throws Error {
        yield client.request_json("DELETE",
                                  "/ai/providers/credentials/" + provider,
                                  null,
                                  null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
    }

    public static async void set_ai_provider_enabled(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                     string provider,
                                                     bool enabled) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("provider");
        body.add_string_value(provider);
        body.set_member_name("enabled");
        body.add_boolean_value(enabled);
        body.end_object();
        yield client.request_json("PUT",
                                  "/ai/providers/settings",
                                  client.json_string_from_builder(body),
                                  null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
    }

    public static async Gee.ArrayList<AiNudge> list_ai_nudges(ApiClient client,
                                                              string project_id,
                                                              string? card_id = null) throws Error {
        var path = "/ai/nudges?project_id=%s".printf(Uri.escape_string(project_id, null, false));
        if (card_id != null && card_id.length > 0) {
            path += "&card_id=%s".printf(Uri.escape_string(card_id, null, false));
        }
        var root = yield client.request_json("GET", path, null, null);
        return ApiParsersAi.parse_ai_nudge_list(root);
    }

    public static async void dismiss_ai_nudge(ApiClient client, string nudge_id) throws Error {
        yield client.request_json(
            "POST",
            "/ai/nudges/%s/dismiss".printf(Uri.escape_string(nudge_id, null, false)),
            "",
            null
        );
    }

    public static async NudgeEvaluationResult evaluate_nudge_candidate(ApiClient client,
                                                                       string kind,
                                                                       string project_id,
                                                                       string? card_id,
                                                                       int64 created_at,
                                                                       Json.Object facts,
                                                                       string? basis_fingerprint = null,
                                                                       string? basis_commit = null) throws Error {
        var body = new Json.Builder();
        var facts_node = new Json.Node(Json.NodeType.OBJECT);
        facts_node.set_object(facts);
        body.begin_object();
        body.set_member_name("kind");
        body.add_string_value(kind);
        body.set_member_name("project_id");
        body.add_string_value(project_id);
        if (card_id != null && card_id.length > 0) {
            body.set_member_name("card_id");
            body.add_string_value(card_id);
        }
        body.set_member_name("created_at");
        body.add_int_value(created_at);
        if (basis_fingerprint != null && basis_fingerprint.length > 0) {
            body.set_member_name("basis_fingerprint");
            body.add_string_value(basis_fingerprint);
        }
        if (basis_commit != null && basis_commit.length > 0) {
            body.set_member_name("basis_commit");
            body.add_string_value(basis_commit);
        }
        body.set_member_name("facts");
        body.add_value(facts_node);
        body.end_object();

        var root = yield client.request_json("POST",
                                             "/ai/nudges/evaluate",
                                             client.json_string_from_builder(body),
                                             null);
        return ApiParsersAi.parse_nudge_evaluation(root);
    }
}

}
