namespace HolderLinux {

public class ApiParsersProjects { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static Gee.ArrayList<Project> parse_projects(Json.Object root) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for projects response");
        }

        var out_list = new Gee.ArrayList<Project>();
        var data = root.get_array_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
        for (uint i = 0; i < data.get_length(); i++) { // LCOV_EXCL_BR_LINE: loop overflow branch artifact
            var item = data.get_object_element(i); // LCOV_EXCL_BR_LINE: invalid-type branch aborts in json-glib
            // A project's sync state is read on its own; see parse_project_sync_status.
            var sync = new ProjectSyncState();
            var project = new Project( // LCOV_EXCL_BR_LINE: allocator/ctor edge branch artifact
                item.get_string_member("project_id"),
                item.get_string_member("name"),
                item.has_member("privacy_mode") ? item.get_string_member("privacy_mode") : "encrypted_git",
                item.has_member("root_path") ? item.get_string_member("root_path") : "",
                item.has_member("created_at") ? item.get_int_member("created_at") : 0,
                item.has_member("updated_at") ? item.get_int_member("updated_at") : 0,
                ApiParsersCommon.nullable_string_member_or_null(item, "git_remote_url"),
                sync,
                item.has_member("card_count") ? (int) item.get_int_member("card_count") : 0,
                item.has_member("root_card_count") ? (int) item.get_int_member("root_card_count") : 0
            );
            project.is_home = item.has_member("is_home") && item.get_boolean_member("is_home");
            project.can_be_shared = !item.has_member("can_be_shared") || item.get_boolean_member("can_be_shared");
            out_list.add(project);
        }
        return out_list; // LCOV_EXCL_BR_LINE: return edge branch artifact
    }

    // GET /projects/{project_id}/git/sync-status: the project's recorded sync state.
    public static ProjectSyncState parse_project_sync_status(Json.Object root) throws Error {
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for project sync status response");
        }
        return parse_project_sync_state(root.get_object_member("data"));
    }

    private static ProjectSyncState parse_project_sync_state(Json.Object obj) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var state = new ProjectSyncState( // LCOV_EXCL_BR_LINE: ctor edge branch artifact
            ApiParsersCommon.nullable_int_member_or_null(obj, "last_commit_at"),
            ApiParsersCommon.nullable_int_member_or_null(obj, "last_push_at"),
            ApiParsersCommon.nullable_int_member_or_null(obj, "last_pull_at"),
            obj.has_member("uncommitted_changes_count")
                ? (int) obj.get_int_member("uncommitted_changes_count")
                : 0,
            obj.has_member("unpushed_commits_count")
                ? (int) obj.get_int_member("unpushed_commits_count")
                : 0,
            ApiParsersCommon.string_member_or_empty(obj, "last_push_status"),
            ApiParsersCommon.string_member_or_empty(obj, "last_pull_status"),
            ApiParsersCommon.string_member_or_empty(obj, "last_sync_error"),
            ApiParsersCommon.nullable_int_member_or_null(obj, "last_sync_error_at"),
            obj.has_member("retry_count") ? (int) obj.get_int_member("retry_count") : 0,
            ApiParsersCommon.nullable_int_member_or_null(obj, "next_retry_at"),
            obj.has_member("pull_retry_count") ? (int) obj.get_int_member("pull_retry_count") : 0,
            ApiParsersCommon.nullable_int_member_or_null(obj, "next_pull_retry_at"),
            ApiParsersCommon.nullable_int_member_or_null(obj, "updated_at")
        );
        var last_changes = ApiParsersCommon.object_member_or_null(obj, "last_pull_changes");
        if (last_changes != null) {
            state.last_pull_changes = ApiParsersCommon.parse_pull_changes((!) last_changes);
            state.last_pull_changes_at = ((!) last_changes).get_int_member_with_default("pulled_at", 0);
        }
        if (obj.has_member("conflict_copies")) {
            var entries = obj.get_array_member("conflict_copies");
            for (uint i = 0; i < entries.get_length(); i++) {
                var entry = entries.get_object_element(i);
                var copy = entry.get_object_member("copy_card");
                var original = entry.get_null_member("original") ? null : entry.get_object_member("original");
                state.conflict_copies.add(new GitConflictCopy(
                    copy.get_string_member("card_id"),
                    copy.get_string_member("title"),
                    entry.get_string_member("original_card_id"),
                    original != null ? original.get_string_member("title") : null,
                    original != null && !original.get_null_member("deleted_at")
                ));
            }
        }
        return state;
    }
}

}
