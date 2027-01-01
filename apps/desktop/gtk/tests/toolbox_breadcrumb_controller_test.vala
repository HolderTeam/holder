using GLib;

namespace HolderLinux {

internal class SelectionIntentOrchestrator : Object {
    public int project_selection_requested_calls = 0;
    public string? last_project_id = null;
    public string delayed_project_id = "";
    public uint delay_ms = 0;

    public async void select_project_with_transition(string project_id) {
        project_selection_requested_calls++;
        last_project_id = project_id;
        if (delay_ms > 0 && project_id == delayed_project_id) {
            SourceFunc resume = select_project_with_transition.callback;
            Timeout.add(delay_ms, () => {
                resume();
                return Source.REMOVE;
            });
            yield;
        }
    }
}

}

namespace HolderLinuxTests {

private delegate bool ConditionFunc();

private bool wait_for_condition(ConditionFunc condition, uint timeout_ms = 1500) {
    var loop = new MainLoop();
    uint timeout_id = 0;
    uint poll_id = 0;
    bool ok = false;

    poll_id = Timeout.add(10, () => {
        if (condition()) {
            ok = true;
            poll_id = 0;
            loop.quit();
            return Source.REMOVE;
        }
        return Source.CONTINUE;
    });
    timeout_id = Timeout.add(timeout_ms, () => {
        timeout_id = 0;
        loop.quit();
        return Source.REMOVE;
    });

    loop.run();
    if (timeout_id != 0) {
        Source.remove(timeout_id);
    }
    if (poll_id != 0) {
        Source.remove(poll_id);
    }
    return ok;
}

private int run_navigate(HolderLinux.ToolboxBreadcrumbController controller,
                         int segment_index, string? project_id) {
    bool done = false;
    int help_calls = 0;
    controller.navigate.begin("connections", segment_index, project_id, (tool_id) => {
        assert(tool_id == "connections");
        help_calls++;
    }, (obj, res) => {
        controller.navigate.end(res);
        done = true;
    });
    assert(wait_for_condition(() => done));
    return help_calls;
}

private void test_the_tools_name_shows_its_help() {
    var intents = new HolderLinux.SelectionIntentOrchestrator();
    var controller = new HolderLinux.ToolboxBreadcrumbController(intents);
    assert(run_navigate(controller, 0, "p1") == 1);
    assert(intents.project_selection_requested_calls == 0);
}

private void test_the_projects_name_selects_the_project() {
    var intents = new HolderLinux.SelectionIntentOrchestrator();
    intents.delayed_project_id = "p1";
    intents.delay_ms = 20;
    var controller = new HolderLinux.ToolboxBreadcrumbController(intents);
    assert(run_navigate(controller, 1, "p1") == 0);
    assert(intents.project_selection_requested_calls == 1);
    assert(intents.last_project_id == "p1");
}

private void test_nothing_happens_without_a_project_or_for_the_card() {
    var intents = new HolderLinux.SelectionIntentOrchestrator();
    var controller = new HolderLinux.ToolboxBreadcrumbController(intents);
    assert(run_navigate(controller, 1, null) == 0);
    assert(run_navigate(controller, 1, "  ") == 0);
    assert(run_navigate(controller, 2, "p1") == 0);
    assert(intents.project_selection_requested_calls == 0);
}

public static int main(string[] args) {
    Test.init(ref args);
    var prefix = "/holder/toolbox-breadcrumb/";
    Test.add_func(prefix + "tool-help", test_the_tools_name_shows_its_help);
    Test.add_func(prefix + "project", test_the_projects_name_selects_the_project);
    Test.add_func(prefix + "nothing-to-do", test_nothing_happens_without_a_project_or_for_the_card);
    return Test.run();
}

}
