using GLib;

namespace HolderLinuxTests {

private void test_run_ai_stream_parses_sse_and_raw_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(
        200,
        "event: token\n"
        + "data: {\"piece\":\"Hello\"}\n"
        + "\n"
        + "event: done\n"
        + "data: not-json\n"
        + "\n"
    );

    bool done = false;
    bool ok = true;
    string first_event = "";
    string first_piece = "";
    string second_event = "";
    string second_raw = "";

    HolderLinux.ApiClientAiStream.run.begin(
        transport,
        "http://127.0.0.1:8080",
        "token-123",
        "hello",
        "project-1",
        "thread-1",
        "card-1",
        "Card",
        "Body",
        (event_name, payload) => {
            if (first_event == "") {
                first_event = event_name;
                first_piece = payload.get_string_member("piece");
            } else {
                second_event = event_name;
                second_raw = payload.get_string_member("raw");
            }
        },
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                ok = false;
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(first_event == "token");
    assert(first_piece == "Hello");
    assert(second_event == "done");
    assert(second_raw == "not-json");
    assert(transport.last_method == "POST");
    assert(transport.last_uri == "http://127.0.0.1:8080/ai/runs");
    assert(transport.last_accept == "text/event-stream");
    assert(transport.last_auth == "Bearer token-123");
    assert(transport.last_content_type == "application/json");
}

private void test_run_ai_stream_http_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(503, "{\"error\":\"down\"}");

    bool done = false;
    bool got_http = false;
    HolderLinux.ApiClientAiStream.run.begin(
        transport,
        "http://127.0.0.1:8080",
        "token-123",
        "hello",
        null,
        null,
        null,
        null,
        null,
        (event_name, payload) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                got_http = (e is HolderLinux.ApiError.HTTP);
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_http);
}

private void test_run_ai_stream_transport_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream_throw("dial failed");

    bool done = false;
    bool got_transport = false;
    HolderLinux.ApiClientAiStream.run.begin(
        transport,
        "http://127.0.0.1:8080",
        "token-123",
        "hello",
        null,
        null,
        null,
        null,
        null,
        (event_name, payload) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                got_transport = (e is HolderLinux.ApiError.TRANSPORT);
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_transport);
}

private void test_run_ai_stream_sse_read_error_maps_to_transport() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream_read_throw(200, "read failed");

    bool done = false;
    bool got_transport = false;
    bool message_has_prefix = false;
    HolderLinux.ApiClientAiStream.run.begin(
        transport,
        "http://127.0.0.1:8080",
        "token-123",
        "hello",
        null,
        null,
        null,
        null,
        null,
        (event_name, payload) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                got_transport = (e is HolderLinux.ApiError.TRANSPORT);
                message_has_prefix = e.message.contains("SSE read error:");
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_transport);
    assert(message_has_prefix);
}

private void test_run_ai_stream_eof_without_blank_line_emits_last_event() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(200, "event: done\ndata: {\"ok\":true}\n");

    bool done = false;
    bool ok = true;
    string event_name = "";
    bool payload_ok = false;
    HolderLinux.ApiClientAiStream.run.begin(
        transport,
        "http://127.0.0.1:8080",
        "token-123",
        "hello",
        null,
        null,
        null,
        null,
        null,
        (name, payload) => {
            event_name = name;
            payload_ok = payload.get_boolean_member("ok");
        },
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                ok = false;
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(event_name == "done");
    assert(payload_ok);
}

private void test_run_ai_stream_serializes_runner_and_model_fields() {
    var body = HolderLinux.ApiClientAiStream.build_request_body_text(
        "hello",
        null,
        null,
        null,
        null,
        null,
        "runner-local",
        "qwen3:4b"
    );

    assert(body.contains("\"runner_id\":\"runner-local\""));
    assert(body.contains("\"model\":\"qwen3:4b\""));
}

private void test_cloud_runs_send_only_the_open_card_reference() {
    foreach (var runner in new string[] {
        HolderLinux.AiRunTarget.CHATGPT_PLAN, HolderLinux.AiRunTarget.for_api_key("mechatropic"), "auto-local"
    }) {
        var body = HolderLinux.ApiClientAiStream.build_request_body_text(
            "hello", "project", "thread", "card-1", "Private title", "Private body", runner
        );
        assert(body.contains("\"card_id\":\"card-1\""));
        assert(body.contains("Private title") == (runner == "auto-local"));
        assert(body.contains("Private body") == (runner == "auto-local"));
        assert(!body.contains("draft_cards"));
        var draft = HolderLinux.ApiClientAiStream.build_request_body_text(
            "Draft three", "project", "thread", null, null, null, runner, null, true
        );
        assert(draft.contains("\"draft_cards\":true"));
        assert(!body.contains("edit_revision") && !draft.contains("edit_revision"));
        var edit = HolderLinux.ApiClientAiStream.build_request_body_text(
            "Rewrite", "project", "thread", "card-1", "Private title", "Unsaved", runner, null, false, "v1"
        );
        assert(edit.contains("\"edit_revision\":\"v1\"") && edit.contains("\"card_id\":\"card-1\""));
        assert(!edit.contains("Private title") && !edit.contains("Unsaved") && !edit.contains("draft_cards"));
        var suggestions = HolderLinux.ApiClientAiStream.build_request_body_text(
            "Organise", "project", "thread", "card-1", "Private title", "Unsaved", runner, null, false, null, "v2"
        );
        assert(suggestions.contains("\"connections_revision\":\"v2\""));
        assert(suggestions.contains("\"card_id\":\"card-1\"") && !suggestions.contains("edit_revision"));
        assert(!suggestions.contains("Unsaved") && !suggestions.contains("Private title"));
        var plan = HolderLinux.ApiClientAiStream.build_request_body_text(
            "Plan", "project", "thread", "card-1", "Private title", "Unsaved", runner, null, false, null, null, "v3"
        );
        assert(plan.contains("\"plan_revision\":\"v3\"") && plan.contains("\"card_id\":\"card-1\""));
        assert(plan.contains("\"plan_lookups\":true"));
        assert(!edit.contains("plan_lookups") && !suggestions.contains("plan_lookups") && !draft.contains("plan_lookups"));
        assert(!plan.contains("Unsaved") && !plan.contains("Private title") && !plan.contains("connections_revision"));
    }
}

private void test_run_ai_stream_asks_for_the_chatgpt_plan() {
    var body = HolderLinux.ApiClientAiStream.build_request_body_text(
        "hello", null, null, null, null, null, HolderLinux.AiRunTarget.CHATGPT_PLAN, "gpt-example"
    );
    assert(body.contains("\"provider\":\"chadjeopardy\""));
    assert(body.contains("\"cloud_auth\":\"plan\""));
    assert(body.contains("\"model\":\"gpt-example\""));
    assert(!body.contains("runner_id"));
}

private void test_run_ai_stream_asks_for_an_api_key() {
    var body = HolderLinux.ApiClientAiStream.build_request_body_text(
        "hello", null, null, null, null, null, HolderLinux.AiRunTarget.for_api_key("mechatropic")
    );
    assert(body.contains("\"provider\":\"mechatropic\""));
    assert(body.contains("\"cloud_auth\":\"api_key\""));
    assert(!body.contains("runner_id"));
}

private void test_run_ai_stream_reports_why_a_run_was_refused() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(503, "{\"ok\":false,\"error\":{\"code\":\"provider_sign_in_required\","
                                  + "\"message\":\"Sign in again.\"}}");
    string message = "";
    HolderLinux.ApiClientAiStream.run.begin(
        transport, "http://127.0.0.1:8080", "token-123", "hello", null, null, null, null, null,
        (event_name, payload) => {}, HolderLinux.AiRunTarget.CHATGPT_PLAN, null,
        false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                message = e.message;
            }
        }
    );
    assert(wait_for_condition(() => message != ""));
    assert(message == "Sign in again.");
}

private void test_sse_preserves_field_whitespace() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(200,
        "event:  custom \n"
        + "data:  leading and trailing  \n"
        + "data:\ttabbed\t\n\n"
        + "event:done\ndata:no-space  \n\n");
    bool done = false;
    bool ok = true;
    var names = new Gee.ArrayList<string>();
    var values = new Gee.ArrayList<string>();
    HolderLinux.ApiClientAiStream.run.begin(
        transport, "http://127.0.0.1:8080", "token", "hello",
        null, null, null, null, null,
        (name, payload) => {
            names.add(name);
            values.add(payload.get_string_member("raw"));
        }, null, null, false, null, null, null, (obj, res) => {
            try {
                HolderLinux.ApiClientAiStream.run.end(res);
            } catch (Error e) {
                ok = false;
            }
            done = true;
        });
    assert(wait_for_condition(() => done));
    assert(ok);
    assert(names.size == 2);
    assert(names[0] == " custom ");
    assert(values[0] == " leading and trailing  \n\ttabbed\t");
    assert(names[1] == "done");
    assert(values[1] == "no-space  ");
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/api_client_ai_stream/cloud_card_reference", test_cloud_runs_send_only_the_open_card_reference);
    Test.add_func("/api_client_ai_stream/chatgpt_plan_request", test_run_ai_stream_asks_for_the_chatgpt_plan);
    Test.add_func("/api_client_ai_stream/api_key_request", test_run_ai_stream_asks_for_an_api_key);
    Test.add_func("/api_client_ai_stream/refused_run_message", test_run_ai_stream_reports_why_a_run_was_refused);
    Test.add_func("/api_client_ai_stream/preserves_field_whitespace", test_sse_preserves_field_whitespace);

    Test.add_func("/api_client_ai_stream/run_ai_stream_parses_sse_and_raw_data",
                  test_run_ai_stream_parses_sse_and_raw_data);
    Test.add_func("/api_client_ai_stream/run_ai_stream_http_error",
                  test_run_ai_stream_http_error);
    Test.add_func("/api_client_ai_stream/run_ai_stream_transport_error",
                  test_run_ai_stream_transport_error);
    Test.add_func("/api_client_ai_stream/run_ai_stream_sse_read_error_maps_to_transport",
                  test_run_ai_stream_sse_read_error_maps_to_transport);
    Test.add_func("/api_client_ai_stream/run_ai_stream_eof_without_blank_line_emits_last_event",
                  test_run_ai_stream_eof_without_blank_line_emits_last_event);
    Test.add_func("/api_client_ai_stream/run_ai_stream_serializes_runner_and_model_fields",
                  test_run_ai_stream_serializes_runner_and_model_fields);

    return Test.run();
}

}
