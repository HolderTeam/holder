namespace HolderLinux {

public class ApiParsersGit { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static GitTestRemoteResult parse_git_test_remote_result(Json.Object data) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var server = ApiParsersCommon.object_member_or_null(data, "server");
        return new GitTestRemoteResult( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            ApiParsersCommon.string_member_or_empty(data, "project_id"),
            ApiParsersCommon.string_member_or_empty(data, "remote_url"),
            ApiParsersCommon.string_member_or_empty(data, "status"),
            data.has_member("remote_has_head") ? data.get_boolean_member("remote_has_head") : false,
            ApiParsersCommon.string_member_or_empty(data, "error_message"),
            server != null && ((!) server).get_boolean_member_with_default("trusted_elsewhere", false)
        );
    }

    public static GitSyncResult parse_git_sync_result(Json.Object root) throws Error {
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) {
            throw new ApiError.PROTOCOL("Missing data for git sync response");
        }
        var pull = ApiParsersCommon.object_member_or_null(data, "pull");
        var push = ApiParsersCommon.object_member_or_null(data, "push");
        if (pull == null || push == null) {
            throw new ApiError.PROTOCOL("Missing pull or push phase for git sync response");
        }
        var pull_phase = new GitPullPhase(
            pull.get_boolean_member_with_default("attempted", false),
            ApiParsersCommon.string_member_or_empty(pull, "status"),
            (int) pull.get_int_member_with_default("conflicts_resolved", 0),
            (int) pull.get_int_member_with_default("hidden_cards_repaired", 0),
            ApiParsersCommon.string_member_or_empty(pull, "error_message")
        );
        var changes = ApiParsersCommon.object_member_or_null(pull, "changes");
        if (changes != null) {
            pull_phase.changes = ApiParsersCommon.parse_pull_changes((!) changes);
        }
        return new GitSyncResult(
            pull_phase,
            push.get_boolean_member_with_default("attempted", false),
            parse_git_push_result(data)
        );
    }

    // POST /projects/{project_id}/git/push answers a sync result; its push phase is the outcome.
    public static GitPushResult parse_git_push_result(Json.Object data, string branch = "") { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var push = data.has_member("push") ? data.get_object_member("push") : new Json.Object();
        var status = ApiParsersCommon.string_member_or_empty(push, "status");
        return new GitPushResult( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            ApiParsersCommon.string_member_or_empty(data, "project_id"),
            ApiParsersCommon.string_member_or_empty(data, "remote_url"),
            branch,
            status,
            push.has_member("ahead_count") ? (int) push.get_int_member("ahead_count") : 0,
            push.has_member("behind_count") ? (int) push.get_int_member("behind_count") : 0,
            ApiParsersCommon.string_member_or_empty(push, "local_head_commit"),
            ApiParsersCommon.string_member_or_empty(push, "error_message"),
            next_action(status)
        );
    }

    // What to do after a push that did not succeed.
    public static string next_action(string status) {
        switch (status) {
        case "non_fast_forward": return "pull_then_retry";
        case "auth_failed": return "fix_auth_then_retry";
        case "not_found": return "fix_remote_url_then_retry";
        case "network_error":
        case "unknown_error": return "retry";
        default: return "";
        }
    }

    public static Gee.ArrayList<GitProviderCatalogEntry> parse_git_provider_catalog(Json.Object root) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var providers = new Gee.ArrayList<GitProviderCatalogEntry>();
        if (!root.has_member("providers")) {
            return providers;
        }
        var items = root.get_array_member("providers"); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
        for (uint i = 0; i < items.get_length(); i++) { // LCOV_EXCL_BR_LINE: loop overflow branch artifact
            var item = items.get_object_element(i); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
            var preferred_transport = "";
            var ssh_example = "";
            var https_example = "";
            var defaults = ApiParsersCommon.object_member_or_null(item, "defaults");
            if (defaults != null) {
                preferred_transport = ApiParsersCommon.string_member_or_empty(defaults, "preferred_transport");
            }

            var transports_summary = "";
            var git = ApiParsersCommon.object_member_or_null(item, "git");
            if (git != null && git.has_member("transports")) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
                var transports = git.get_array_member("transports");
                var sb = new StringBuilder();
                for (uint idx = 0; idx < transports.get_length(); idx++) {
                    if (idx > 0) {
                        sb.append(", "); // LCOV_EXCL_BR_LINE: branch edge artifact in loop
                    }
                    sb.append(transports.get_string_element(idx));
                }
                transports_summary = sb.str;
                var examples = ApiParsersCommon.object_member_or_null(git, "examples");
                if (examples != null) {
                    ssh_example = ApiParsersCommon.string_member_or_empty(examples, "ssh");
                    https_example = ApiParsersCommon.string_member_or_empty(examples, "https");
                }
            }

            providers.add(new GitProviderCatalogEntry( // LCOV_EXCL_BR_LINE: allocator/ctor edge branch artifact
                ApiParsersCommon.string_member_or_empty(item, "id"),
                ApiParsersCommon.string_member_or_empty(item, "name"),
                ApiParsersCommon.string_member_or_empty(item, "kind"),
                preferred_transport,
                transports_summary,
                ssh_example,
                https_example
            ));
        }
        return providers; // LCOV_EXCL_BR_LINE: return edge branch artifact
    }
}

}
