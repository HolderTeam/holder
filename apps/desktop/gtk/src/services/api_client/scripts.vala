namespace HolderLinux {

internal class ApiClientScriptsEndpoints : Object {
    private static string path(string project_id, string card_id = "") {
        var all = "/scripts/projects/%s".printf(Uri.escape_string(project_id));
        return card_id == "" ? all : all + "/" + Uri.escape_string(card_id);
    }

    private static Json.Object data_of(Json.Object root) throws Error {
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) throw new ApiError.PARSE("Holder received an unreadable answer about scripts.");
        return (!) data;
    }

    private static Json.Object part(Json.Object data, string name) throws Error {
        var found = ApiParsersCommon.object_member_or_null(data, name);
        if (found == null) throw new ApiError.PARSE("Holder received an incomplete answer about scripts.");
        return (!) found;
    }

    private static int64 time_of(Json.Object data, string name) {
        return data.has_member(name) && !data.get_null_member(name) ? data.get_int_member(name) : 0;
    }

    private static ScriptRun parse_run(Json.Object data) {
        return new ScriptRun(data.get_string_member_with_default("run_id", ""),
                             data.get_string_member_with_default("status", ""),
                             time_of(data, "started_at"), time_of(data, "ended_at"));
    }

    private static ScriptSummary parse_script(Json.Object data) {
        var last = ApiParsersCommon.object_member_or_null(data, "last_run");
        return new ScriptSummary(data.get_string_member_with_default("card_id", ""),
                                 data.get_string_member_with_default("revision", ""),
                                 data.get_string_member_with_default("title", ""),
                                 data.get_string_member_with_default("description", ""),
                                 data.get_string_member_with_default("permission", "none"),
                                 last != null ? parse_run((!) last) : null);
    }

    private static Json.Array array_of(Json.Object data, string name) throws Error {
        var found = data.get_member(name);
        if (found == null || ((!) found).get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PARSE("Holder received an incomplete answer about scripts.");
        return ((!) found).get_array();
    }

    public static async Gee.ArrayList<ScriptSummary> list(ApiClient client, string project_id) throws Error {
        var root = yield client.request_json("GET", path(project_id), null, null);
        var scripts = new Gee.ArrayList<ScriptSummary>();
        foreach (unowned var item in array_of(data_of(root), "scripts").get_elements())
            scripts.add(parse_script(item.get_object()));
        return scripts;
    }

    public static async ScriptDetails details(ApiClient client, string method, string project_id, string card_id,
                                              string what, string? code) throws Error {
        string? body = null;
        if (code != null) {
            var object = new Json.Object();
            object.set_string_member("code", (!) code);
            var node = new Json.Node(Json.NodeType.OBJECT);
            node.set_object(object);
            body = Json.to_string(node, false);
        }
        var root = yield client.request_json(method, path(project_id, card_id) + what, body, null);
        var data = data_of(root);
        var runs = new Gee.ArrayList<ScriptRun>();
        foreach (unowned var item in array_of(data, "runs").get_elements()) runs.add(parse_run(item.get_object()));
        return new ScriptDetails(parse_script(part(data, "script")),
                                 ApiParsersCommon.nullable_string_member_or_null(data, "code"),
                                 ApiParsersCommon.nullable_string_member_or_null(data, "allowed_code"),
                                 time_of(data, "allowed_at"), runs);
    }

    public static async ScriptRun run(ApiClient client, string project_id, string card_id) throws Error {
        return parse_run(data_of(yield client.request_json("POST", path(project_id, card_id) + "/runs", null, null)));
    }

    public static async ScriptRunDetails run_details(ApiClient client, string method, string run_id,
                                                     string what) throws Error {
        var root = yield client.request_json(
            method, "/scripts/runs/%s%s".printf(Uri.escape_string(run_id), what), null, null);
        var data = data_of(root);
        return new ScriptRunDetails(parse_run(part(data, "run")), data.get_string_member_with_default("code", ""),
                                    data.get_string_member_with_default("output", ""));
    }

    public static async string create(ApiClient client, string project_id, string title, string content) throws Error {
        var object = new Json.Object();
        object.set_string_member("title", title);
        object.set_string_member("content", content);
        object.set_string_member("card_type", "script");
        var node = new Json.Node(Json.NodeType.OBJECT);
        node.set_object(object);
        var root = yield client.request_json("POST", "/projects/%s/cards".printf(Uri.escape_string(project_id)),
                                             Json.to_string(node, false), null);
        return data_of(root).get_string_member_with_default("card_id", "");
    }
}

}
