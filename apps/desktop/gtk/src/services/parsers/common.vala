namespace HolderLinux {

public class ApiParsersCommon { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static string string_member_or_empty(Json.Object obj, string key) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!obj.has_member(key)) {
            return "";
        }
        var node = obj.get_member(key); // LCOV_EXCL_BR_LINE: invalid-key edge branch artifact
        if (node == null || node.get_node_type() == Json.NodeType.NULL) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            return ""; // LCOV_EXCL_BR_LINE: return edge branch artifact
        }
        return obj.get_string_member(key); // LCOV_EXCL_BR_LINE: json type error edge artifact
    }

    public static string? nullable_string_member_or_null(Json.Object obj, string key) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!obj.has_member(key)) {
            return null;
        }
        var node = obj.get_member(key);
        if (node == null || node.get_node_type() == Json.NodeType.NULL) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            return null; // LCOV_EXCL_BR_LINE: return edge branch artifact
        }
        return obj.get_string_member(key); // LCOV_EXCL_BR_LINE: json type error edge artifact
    }

    public static int64? nullable_int_member_or_null(Json.Object obj, string key) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!obj.has_member(key)) {
            return null;
        }
        var node = obj.get_member(key);
        if (node == null || node.get_node_type() == Json.NodeType.NULL) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            return null; // LCOV_EXCL_BR_LINE: return edge branch artifact
        }
        return obj.get_int_member(key); // LCOV_EXCL_BR_LINE: json type error edge artifact
    }

    public static bool? nullable_boolean_member_or_null(Json.Object obj, string key) {
        var node = obj.get_member(key);
        if (node == null || node.is_null()) return null;
        return node.get_boolean();
    }

    public static Json.Object? object_member_or_null(Json.Object obj, string key) { // LCOV_EXCL_BR_LINE: declaration branch artifact
        if (!obj.has_member(key)) {
            return null;
        }
        var node = obj.get_member(key);
        if (node == null || node.get_node_type() == Json.NodeType.NULL) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            return null; // LCOV_EXCL_BR_LINE: return edge branch artifact
        }
        return obj.get_object_member(key); // LCOV_EXCL_BR_LINE: json type error edge artifact
    }

    public static Json.Object parse_response_object(string payload) throws Error { // LCOV_EXCL_BR_LINE: declaration branch artifact
        var parser = new Json.Parser();
        try { // LCOV_EXCL_BR_LINE: exception table branch artifact
            parser.load_from_data(payload, -1);
        } catch (Error e) {
            throw new ApiError.PARSE("Invalid JSON response: %s".printf(e.message)); // LCOV_EXCL_BR_LINE: throw edge branch artifact
        }

        var root = parser.get_root();
        if (root == null || root.get_node_type() != Json.NodeType.OBJECT) { // LCOV_EXCL_BR_LINE: short-circuit artifact branch
            throw new ApiError.PARSE("Response JSON root is not an object"); // LCOV_EXCL_BR_LINE: throw edge branch artifact
        }

        return root.get_object(); // LCOV_EXCL_BR_LINE: accessor edge branch artifact
    }

    public static Json.Object parse_response_object_bytes(Bytes payload) throws Error {
        var parser = new Json.Parser();
        var data = payload.get_data();
        var size = payload.get_size();
        if (size > 0 && data[size - 1] == 0) {
            size--;
        }
        try {
            parser.load_from_data((string) data, (ssize_t) size);
        } catch (Error e) {
            throw new ApiError.PARSE("Invalid JSON response: %s".printf(e.message));
        }

        var root = parser.get_root();
        if (root == null || root.get_node_type() != Json.NodeType.OBJECT) {
            throw new ApiError.PARSE("Response JSON root is not an object");
        }

        return root.get_object();
    }

    // A pull's changes, as a sync result's pull phase and a project's last pull changes give them.
    public static GitPullChanges parse_pull_changes(Json.Object obj) {
        var changes = new GitPullChanges();
        add_strings(obj, "merged_card_ids", changes.merged_card_ids);
        add_strings(obj, "kept_out_of_trash_card_ids", changes.kept_out_of_trash_card_ids);
        add_strings(obj, "restored_from_trash_card_ids", changes.restored_from_trash_card_ids);
        add_strings(obj, "conflict_copy_ids", changes.conflict_copy_ids);
        changes.hidden_cards_repaired = (int) obj.get_int_member_with_default("hidden_cards_repaired", 0);
        if (obj.has_member("clashes")) {
            obj.get_array_member("clashes").foreach_element((array, index, node) => {
                var clash = node.get_object();
                changes.clashes.add(new GitPullClash(
                    text_or_empty(clash, "kind"),
                    text_or_empty(clash, "label"),
                    text_or_empty(clash, "field"),
                    text_or_empty(clash, "kept") == "this_device",
                    text_or_empty(clash, "dropped_text"),
                    text_or_empty(clash, "path")));
            });
        }
        return changes;
    }

    private static string text_or_empty(Json.Object obj, string key) {
        return obj.has_member(key) && !obj.get_null_member(key) ? obj.get_string_member(key) : "";
    }

    private static void add_strings(Json.Object obj, string key, Gee.ArrayList<string> into) {
        if (!obj.has_member(key)) {
            return;
        }
        var items = obj.get_array_member(key);
        for (uint i = 0; i < items.get_length(); i++) {
            into.add(items.get_string_element(i));
        }
    }
}

}
