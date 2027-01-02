using GLib;

namespace HolderLinuxTests {

private const string SCRIPT = "{\"card_id\":\"c 1\",\"revision\":\"abc\",\"title\":\"New Papers\",\"description\":\"Finds papers.\"," +
    "\"permission\":\"allowed\",\"last_run\":{\"run_id\":\"r1\",\"card_id\":\"c 1\",\"started_at\":5,\"ended_at\":8," +
    "\"status\":\"finished\"}}";
private const string DETAILS = "{\"script\":" + SCRIPT + ",\"code\":\"print(1)\",\"allowed_code\":\"print(1)\"," +
    "\"allowed_at\":4,\"runs\":[{\"run_id\":\"r1\",\"card_id\":\"c 1\",\"started_at\":5,\"ended_at\":null," +
    "\"status\":\"running\"}]}";
private const string RUN = "{\"run\":{\"run_id\":\"r 1\",\"card_id\":\"c 1\",\"started_at\":5,\"ended_at\":null," +
    "\"status\":\"running\"},\"code\":\"print(1)\",\"output\":\"1\\n\"}";

private class ScriptsClientFixture : Object {
    public FakeApiHttpTransport transport = new FakeApiHttpTransport();
    public HolderLinux.ApiClient client;

    public ScriptsClientFixture() {
        client = new HolderLinux.ApiClient("http://127.0.0.1:8080", "token", transport);
    }

    public void answer(string data) {
        transport.enqueue_read(200, "{\"ok\":true,\"data\":%s}".printf(data));
    }

    public void sent(string method, string path) {
        assert(transport.last_method == method);
        assert(transport.last_uri == "http://127.0.0.1:8080" + path);
    }
}

private AsyncResult wait_for(ref AsyncResult? result) {
    while (result == null) MainContext.default().iteration(true);
    return (!) result;
}

private void test_scripts_and_permission() throws Error {
    var f = new ScriptsClientFixture();
    AsyncResult? result = null;
    f.answer("{\"scripts\":[" + SCRIPT + ",{\"card_id\":\"c2\",\"title\":\"Other\",\"description\":\"\"," +
             "\"permission\":\"none\",\"last_run\":null}]}");
    f.client.list_scripts.begin("p 1", (o, r) => { result = r; });
    var scripts = f.client.list_scripts.end(wait_for(ref result));
    f.sent("GET", "/scripts/projects/p%201");
    assert(scripts.size == 2 && scripts[0].title == "New Papers" && scripts[0].description == "Finds papers.");
    assert(scripts[0].permission == "allowed" && ((!) scripts[0].last_run).ended_at == 8);
    assert(scripts[1].last_run == null);

    result = null;
    f.answer(DETAILS);
    f.client.get_script.begin("p1", "c 1", (o, r) => { result = r; });
    var details = f.client.get_script.end(wait_for(ref result));
    f.sent("GET", "/scripts/projects/p1/c%201");
    assert(details.script.revision == "abc");
    assert(details.code == "print(1)" && details.allowed_code == "print(1)" && details.allowed_at == 4);
    assert(details.runs.size == 1 && details.runs[0].running && details.runs[0].ended_at == 0);

    result = null;
    f.answer(DETAILS);
    f.client.allow_script.begin("p1", "c 1", "print(\"ü\")\n", (o, r) => { result = r; });
    f.client.allow_script.end(wait_for(ref result));
    f.sent("PUT", "/scripts/projects/p1/c%201/permission");

    result = null;
    f.answer(DETAILS.replace("\"allowed_code\":\"print(1)\",\"allowed_at\":4", "\"allowed_code\":null,\"allowed_at\":null"));
    f.client.forbid_script.begin("p1", "c 1", (o, r) => { result = r; });
    details = f.client.forbid_script.end(wait_for(ref result));
    f.sent("DELETE", "/scripts/projects/p1/c%201/permission");
    assert(details.allowed_code == null && details.allowed_at == 0);

    result = null;
    f.answer("{\"card_id\":\"new\"}");
    f.client.create_script.begin("p1", "New Script", "text", (o, r) => { result = r; });
    assert(f.client.create_script.end(wait_for(ref result)) == "new");
    f.sent("POST", "/projects/p1/cards");
}

private void test_runs() throws Error {
    var f = new ScriptsClientFixture();
    AsyncResult? result = null;
    f.answer("{\"run_id\":\"r1\",\"card_id\":\"c1\",\"started_at\":5,\"ended_at\":null,\"status\":\"running\"}");
    f.client.run_script.begin("p1", "c1", (o, r) => { result = r; });
    assert(f.client.run_script.end(wait_for(ref result)).run_id == "r1");
    f.sent("POST", "/scripts/projects/p1/c1/runs");

    result = null;
    f.answer(RUN);
    f.client.get_script_run.begin("r 1", (o, r) => { result = r; });
    var run = f.client.get_script_run.end(wait_for(ref result));
    f.sent("GET", "/scripts/runs/r%201");
    assert(run.run.running && run.code == "print(1)" && run.output == "1\n");

    result = null;
    f.answer(RUN.replace("running", "stopped"));
    f.client.stop_script_run.begin("r 1", (o, r) => { result = r; });
    assert(f.client.stop_script_run.end(wait_for(ref result)).run.status == "stopped");
    f.sent("POST", "/scripts/runs/r%201/stop");
}

private void test_unreadable_answers() {
    foreach (var data in new string[] {"null", "{}", "{\"scripts\":5}"}) {
        var f = new ScriptsClientFixture();
        AsyncResult? result = null;
        f.answer(data);
        f.client.list_scripts.begin("p1", (o, r) => { result = r; });
        try {
            f.client.list_scripts.end(wait_for(ref result));
            assert_not_reached();
        } catch (Error e) {
            assert(e.message.contains("about scripts"));
        }
    }
    var f = new ScriptsClientFixture();
    AsyncResult? result = null;
    f.answer("{\"code\":\"\"}");
    f.client.get_script_run.begin("r1", (o, r) => { result = r; });
    try {
        f.client.get_script_run.end(wait_for(ref result));
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.contains("incomplete"));
    }
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/api-client-scripts/permission", () => {
        try { test_scripts_and_permission(); } catch (Error e) { error("%s", e.message); }
    });
    Test.add_func("/api-client-scripts/runs", () => {
        try { test_runs(); } catch (Error e) { error("%s", e.message); }
    });
    Test.add_func("/api-client-scripts/unreadable", test_unreadable_answers);
    return Test.run();
}

}
