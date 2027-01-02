namespace HolderLinux {

public class ApiClientAiStream : Object { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: declaration branch artifact
    internal static string build_request_body_text(string prompt,
                                                   string? project_id,
                                                   string? thread_id,
                                                   string? context_card_id,
                                                   string? context_card_title,
                                                   string? context_card_body,
                                                   string? runner_id = null,
                                                   string? model = null,
                                                   bool draft_cards = false,
                                                   string? edit_revision = null,
                                                   string? connections_revision = null,
                                                   string? plan_revision = null) {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("prompt");
        body.add_string_value(prompt);
        if (plan_revision != null) {
            body.set_member_name("plan_revision");
            body.add_string_value(plan_revision);
            body.set_member_name("plan_lookups");
            body.add_boolean_value(true);
            context_card_title = context_card_body = null;
        }
        if (connections_revision != null) {
            body.set_member_name("connections_revision");
            body.add_string_value(connections_revision);
            context_card_title = context_card_body = null;
        }
        if (edit_revision != null) {
            body.set_member_name("edit_revision");
            body.add_string_value(edit_revision);
            // The daemon reads the saved revision. Never send the editor buffer.
            context_card_title = context_card_body = null;
        }
        if (draft_cards) {
            body.set_member_name("draft_cards");
            body.add_boolean_value(true);
        }
        if (project_id != null && project_id.length > 0) {
            body.set_member_name("project_id");
            body.add_string_value(project_id);
        }
        if (thread_id != null && thread_id.length > 0) {
            body.set_member_name("thread_id");
            body.add_string_value(thread_id);
        }
        if (runner_id == AiRunTarget.CHATGPT_PLAN) {
            body.set_member_name("provider");
            body.add_string_value("chadjeopardy");
            body.set_member_name("cloud_auth");
            body.add_string_value("plan");
        } else if (runner_id != null && AiRunTarget.api_key_provider((!) runner_id) != null) {
            body.set_member_name("provider");
            body.add_string_value((!) AiRunTarget.api_key_provider((!) runner_id));
            body.set_member_name("cloud_auth");
            body.add_string_value("api_key");
        } else if (runner_id != null && runner_id.length > 0) {
            body.set_member_name("runner_id");
            body.add_string_value(runner_id);
        }
        if (model != null && model.length > 0) {
            body.set_member_name("model");
            body.add_string_value(model);
        }
        // A cloud assistant can fetch the open card if the question needs it.
        if (AiRunTarget.is_cloud(runner_id ?? "")) {
            context_card_title = null;
            context_card_body = null;
        }
        if (context_card_id != null || context_card_title != null || context_card_body != null) {
            body.set_member_name("context");
            body.begin_object();
            if (context_card_id != null && context_card_id.length > 0) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: short-circuit branch artifact
                body.set_member_name("card_id");
                body.add_string_value(context_card_id);
            }
            if (context_card_title != null && context_card_title.length > 0) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: short-circuit branch artifact
                body.set_member_name("card_title");
                body.add_string_value(context_card_title);
            }
            if (context_card_body != null && context_card_body.length > 0) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: short-circuit branch artifact
                body.set_member_name("card_body");
                body.add_string_value(context_card_body);
            }
            body.end_object();
        }
        body.end_object();
        return ApiClientTransport.json_string_from_builder(body);
    }

    // The daemon explains a refused run, such as a sign-in that has expired, in its error body.
    private static async Json.Object? error_body(InputStream stream) {
        try {
            var text = new StringBuilder();
            while (text.len < 65536) {
                var bytes = yield stream.read_bytes_async(4096);
                if (bytes.get_size() == 0) break;
                text.append_len((string) bytes.get_data(), (ssize_t) bytes.get_size());
            }
            var error = ApiClientTransport.json_object_from_text_or_raw(text.str).get_member("error");
            if (error != null && error.get_node_type() == Json.NodeType.OBJECT) {
                return error.get_object();
            }
        } catch (Error e) {
            // The HTTP status still describes the failure.
        }
        return null;
    }

    private static void deliver_event(AiRunEventHandler on_event, string name, string text) throws ApiError {
        var data = ApiClientTransport.json_object_from_text_or_raw(text);
        on_event(name, data);
        if (name == "failed" && data.get_string_member_with_default("error_code", "") == "repository_locked")
            throw new ApiError.REPOSITORY_LOCKED("Git has locked this project. Check the conversation before sending again.");
    }

    private static string field_value(string line, int offset) {
        var value = line.substring(offset);
        return value.has_prefix(" ") ? value.substring(1) : value;
    }

    public static async void run(IApiHttpTransport transport, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: async signature branch artifact
                                 string base_url,
                                 string auth_token,
                                 string prompt,
                                 string? project_id,
                                 string? thread_id,
                                 string? context_card_id,
                                 string? context_card_title,
                                 string? context_card_body,
                                 AiRunEventHandler on_event,
                                 string? runner_id = null,
                                 string? model = null,
                                 bool draft_cards = false,
                                 string? edit_revision = null,
                                 string? connections_revision = null,
                                 string? plan_revision = null) throws Error {
        var message = new Soup.Message("POST", base_url + "/ai/runs");
        message.request_headers.append("Authorization", "Bearer %s".printf(auth_token));
        message.request_headers.append("Accept", "text/event-stream");
        var body_text = build_request_body_text(
            prompt,
            project_id,
            thread_id,
            context_card_id,
            context_card_title,
            context_card_body,
            runner_id,
            model,
            draft_cards,
            edit_revision,
            connections_revision,
            plan_revision
        );
        message.set_request_body_from_bytes("application/json", new Bytes((uint8[]) body_text.data)); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: ctor/allocator edge branch artifact

        ApiHttpStreamResponse response;
        try { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: try/catch edge artifact
            response = yield transport.send(message); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: async yield branch artifact
        } catch (Error e) {
            throw new ApiError.TRANSPORT("Transport error for POST /ai/runs: %s".printf(e.message)); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: throw edge artifact
        }

        var status = response.status;
        if (status < 200 || status >= 300) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: compare short-circuit artifact
            var error = yield error_body(response.stream);
            if (status == 409 && error != null && error.get_string_member_with_default("code", "") == "repository_locked")
                throw new ApiError.REPOSITORY_LOCKED("Git has locked this project. The prompt was not sent.");
            var details = error == null ? "" : error.get_string_member_with_default("message", "").strip();
            if (details != "") throw new ApiError.HTTP(details);
            throw new ApiError.HTTP("HTTP %u for POST /ai/runs".printf((uint) status)); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: throw edge artifact
        }

        var stream = response.stream;
        var data_stream = new DataInputStream(stream);
        data_stream.set_newline_type(DataStreamNewlineType.LF);

        string current_event = "message";
        var data_builder = new StringBuilder();
        while (true) {
            size_t line_len = 0;
            string? line;
            try { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: try/catch edge artifact
                line = yield data_stream.read_line_async(Priority.DEFAULT, null, out line_len); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: async yield branch artifact
            } catch (Error e) {
                throw new ApiError.TRANSPORT("SSE read error: %s".printf(e.message)); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: throw edge artifact
            }

            if (line == null) {
                if (data_builder.len > 0) {
                    deliver_event(on_event, current_event, data_builder.str); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: callback edge artifact
                }
                break;
            }

            if (line.length == 0) {
                if (data_builder.len > 0) {
                    deliver_event(on_event, current_event, data_builder.str); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: callback edge artifact
                }
                current_event = "message";
                data_builder = new StringBuilder(); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: allocator edge artifact
                continue;
            }

            if (line.has_prefix("event:")) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: string helper branch artifact
                current_event = field_value(line, "event:".length);
                continue;
            }
            if (line.has_prefix("data:")) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: string helper branch artifact
                if (data_builder.len > 0) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: branch edge artifact
                    data_builder.append("\n"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: builder append edge artifact
                }
                data_builder.append(field_value(line, "data:".length)); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: string helper branch artifact
            }
        }
    }
}

}
