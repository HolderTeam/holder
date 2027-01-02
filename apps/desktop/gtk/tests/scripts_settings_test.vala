using HolderLinuxTests;

private class PythonApi : Object, HolderLinux.IScriptPythonApi {
    public string status = "available";
    public int64 received = 0;
    public string? failure;
    public bool broken;
    public Gee.ArrayList<HolderLinux.ScriptPythonRequest> asked = new Gee.ArrayList<HolderLinux.ScriptPythonRequest>();

    public async HolderLinux.ScriptPythonState script_python(HolderLinux.ScriptPythonRequest request) throws Error {
        asked.add(request);
        if (broken) throw new IOError.FAILED("Holder's service didn't answer.");
        if (request == HolderLinux.ScriptPythonRequest.INSTALL) {
            status = "installing";
            failure = null;
        } else if (request != HolderLinux.ScriptPythonRequest.READ) {
            status = "available";
        }
        return new HolderLinux.ScriptPythonState(status, "3.14.11", 32000000, received, failure);
    }

    public int times(HolderLinux.ScriptPythonRequest request) {
        var count = 0;
        foreach (var one in asked) if (one == request) count++;
        return count;
    }
}

private void settle() {
    while (MainContext.default().iteration(false)) {}
}

private HolderLinux.ScriptsSettings open_view(PythonApi api) {
    var view = new HolderLinux.ScriptsSettings();
    view.set_api_client(api);
    view.load();
    settle();
    return view;
}

private void answer(HolderLinux.ScriptsSettings view, string response) {
    assert(view.asking != null);
    var dialog = (!) view.asking;
    dialog.response(response);
    dialog.force_close();
    settle();
}

private void test_python_is_installed_after_asking() {
    var api = new PythonApi();
    var view = open_view(api);
    string? message = null;
    view.said.connect((text) => message = text);
    assert(view.row.title == "Python isn't installed");
    assert(view.button.label == "Install…" && !view.progress.visible);

    view.button.clicked();
    assert(((!) view.asking).body.contains(GLib.format_size(32000000)));
    answer(view, "no");
    assert(api.times(HolderLinux.ScriptPythonRequest.INSTALL) == 0);

    view.button.clicked();
    answer(view, "yes");
    assert(api.times(HolderLinux.ScriptPythonRequest.INSTALL) == 1);
    assert(view.row.title == "Installing Python…" && view.progress.visible);
    api.received = 16000000;
    assert(wait_for_condition(() => view.row.subtitle == GLib.format_size(16000000) + " of " + GLib.format_size(32000000)));
    assert(view.progress.fraction > 0.4 && view.progress.fraction < 0.5);
    api.received = 32000000;
    assert(wait_for_condition(() => view.row.subtitle == "Almost done"));
    assert(message == null);
    api.status = "installed";
    assert(wait_for_condition(() => view.row.title == "Python 3.14.11"));
    assert(message == "Python is ready");
    assert(view.button.label == "Remove…" && !view.progress.visible);

    // Nothing more to wait for.
    var asked = api.asked.size;
    var later = false;
    Timeout.add(700, () => { later = true; return Source.REMOVE; });
    assert(wait_for_condition(() => later));
    assert(api.asked.size == asked);
}

private void test_an_installation_can_be_cancelled() {
    var api = new PythonApi();
    api.status = "installing";
    var view = open_view(api);
    assert(view.button.label == "Cancel");
    view.button.clicked();
    settle();
    assert(api.times(HolderLinux.ScriptPythonRequest.CANCEL) == 1);
    assert(view.row.title == "Python isn't installed");
}

private void test_python_is_removed_after_asking() {
    var api = new PythonApi();
    api.status = "installed";
    var view = open_view(api);
    view.button.clicked();
    answer(view, "no");
    assert(view.row.title == "Python 3.14.11");
    view.button.clicked();
    answer(view, "yes");
    assert(api.times(HolderLinux.ScriptPythonRequest.REMOVE) == 1);
    assert(view.row.title == "Python isn't installed");
}

private void test_a_failure_is_told_and_can_be_tried_again() {
    var api = new PythonApi();
    api.status = "failed";
    api.failure = "Python could not be downloaded.";
    var view = open_view(api);
    assert(view.row.subtitle == "Python could not be downloaded.");
    assert(view.button.label == "Try Again");
    // They have said yes already.
    view.button.clicked();
    settle();
    assert(view.asking == null);
    assert(api.times(HolderLinux.ScriptPythonRequest.INSTALL) == 1);

    string? message = null;
    view.said.connect((text) => message = text);
    api.broken = true;
    view.button.clicked();
    settle();
    assert(message == "Holder's service didn't answer.");
    assert(view.button.sensitive);
}

private void test_a_daemon_that_does_not_answer_or_has_no_python() {
    var api = new PythonApi();
    api.broken = true;
    var view = open_view(api);
    assert(view.row.subtitle == "Couldn't check whether it is installed");
    api.broken = false;
    api.status = "unsupported";
    view.button.clicked();
    settle();
    assert(view.row.subtitle == "Holder can't install Python on this computer.");
    assert(!view.button.visible);

    view.set_api_client(null);
    assert(view.row.subtitle == "Checking…");
    view.load();
}

int main(string[] args) {
    Test.init(ref args);
    Adw.init();
    Test.add_func("/scripts_settings/install", test_python_is_installed_after_asking);
    Test.add_func("/scripts_settings/cancel", test_an_installation_can_be_cancelled);
    Test.add_func("/scripts_settings/remove", test_python_is_removed_after_asking);
    Test.add_func("/scripts_settings/failure", test_a_failure_is_told_and_can_be_tried_again);
    Test.add_func("/scripts_settings/no_answer", test_a_daemon_that_does_not_answer_or_has_no_python);
    return Test.run();
}
