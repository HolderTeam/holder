using HolderLinuxTests;

private class ScriptsApi : Object, HolderLinux.IScriptsApi, HolderLinux.IScriptPythonApi {
    public string python = "installed";
    public string title = "New Papers";
    public string? code = "print(1)\nprint(2)";
    public string? allowed_code;
    public string? failure;
    public string output = "";
    public bool empty = false;
    public Gee.ArrayList<HolderLinux.ScriptRun> runs = new Gee.ArrayList<HolderLinux.ScriptRun>();
    public Gee.ArrayList<string> asked = new Gee.ArrayList<string>();

    private void note(string what) throws Error {
        asked.add(what);
        if (failure != null) throw new IOError.FAILED((!) failure);
    }

    private HolderLinux.ScriptSummary summary() {
        var permission = allowed_code == null ? "none" : allowed_code == code ? "allowed" : "changed";
        return new HolderLinux.ScriptSummary("s1", version.to_string(), title, "Finds new papers.", permission,
                                             runs.size > 0 ? runs[0] : null);
    }

    private HolderLinux.ScriptDetails details() {
        var copy = new Gee.ArrayList<HolderLinux.ScriptRun>();
        copy.add_all(runs);
        return new HolderLinux.ScriptDetails(summary(), code, allowed_code, allowed_code != null ? 1000 : 0, copy);
    }

    public void end(string status) {
        var run = runs[0];
        runs[0] = new HolderLinux.ScriptRun(run.run_id, status, run.started_at, run.started_at + 3);
    }

    public async HolderLinux.ScriptPythonState script_python(HolderLinux.ScriptPythonRequest request) throws Error {
        return new HolderLinux.ScriptPythonState(python, "3.14.11", 32000000, 0, null);
    }

    public async Gee.ArrayList<HolderLinux.ScriptSummary> list_scripts(string project_id) throws Error {
        note("list " + project_id);
        var scripts = new Gee.ArrayList<HolderLinux.ScriptSummary>();
        if (!empty) scripts.add(summary());
        return scripts;
    }

    public async HolderLinux.ScriptDetails get_script(string project_id, string card_id) throws Error {
        note("get " + card_id);
        return details();
    }

    public async HolderLinux.ScriptDetails allow_script(string project_id, string card_id, string code) throws Error {
        note("allow " + code);
        allowed_code = code;
        return details();
    }

    public async HolderLinux.ScriptDetails forbid_script(string project_id, string card_id) throws Error {
        note("forbid " + card_id);
        allowed_code = null;
        return details();
    }

    public async HolderLinux.ScriptRun run_script(string project_id, string card_id) throws Error {
        note("run " + card_id);
        runs.insert(0, new HolderLinux.ScriptRun("r%d".printf(runs.size + 1), "running",
                                                 new DateTime.now_utc().to_unix()));
        return runs[0];
    }

    public async HolderLinux.ScriptRunDetails get_script_run(string run_id) throws Error {
        foreach (var run in runs)
            if (run.run_id == run_id) return new HolderLinux.ScriptRunDetails(run, "print(1)", output);
        throw new IOError.NOT_FOUND("That run isn't kept any more.");
    }

    public async HolderLinux.ScriptRunDetails stop_script_run(string run_id) throws Error {
        note("stop " + run_id);
        end("stopped");
        return new HolderLinux.ScriptRunDetails(runs[0], "print(1)", output);
    }

    public string text = "Finds new papers.";
    public bool clash = false;
    public string merged = "";
    public int version = 1;

    // Saved on another device, or by a program.
    public void change_elsewhere(string text, string code) {
        this.text = text;
        this.code = code;
        version++;
    }

    public async HolderLinux.CardDetail read_script_card(string project_id, string card_id) throws Error {
        note("read " + card_id);
        return new HolderLinux.CardDetail(card_id, project_id, title, text, 10) { revision = version.to_string() };
    }

    public async HolderLinux.CardDetail save_script_card(HolderLinux.CardDetail card, string title,
                                                         string content) throws Error {
        note("save " + content);
        if (clash) throw new HolderLinux.ApiError.CONFLICT("It changed.");
        this.title = title;
        text = content + merged;
        version++;
        return new HolderLinux.CardDetail(card.card_id, card.project_id, title, text, 11) {
            revision = version.to_string()
        };
    }

    public async void trash_script(string project_id, string card_id) throws Error {
        note("trash " + card_id);
        empty = true;
    }

    public async string create_script(string project_id, string title, string content) throws Error {
        note("create " + title);
        assert(content.contains("```python\n"));
        this.title = title;
        return "s1";
    }
}

private class Fixture : Object {
    public ScriptsApi api = new ScriptsApi();
    public HolderLinux.ScriptsToolView view = new HolderLinux.ScriptsToolView();
    public Gtk.SingleSelection projects;
    public Gtk.Window window;
    public string said = "";
    public string changed = "";

    public Fixture() {
        var store = new GLib.ListStore(typeof(HolderLinux.Project));
        store.append(new HolderLinux.Project("p1", "Garden", "encrypted_git", "/tmp/p1", 10, 10));
        store.append(new HolderLinux.Project("p2", "Soil", "encrypted_git", "/tmp/p2", 10, 10));
        projects = new Gtk.SingleSelection(store);
        view.toast_requested.connect((message) => { said = message; });
        view.cards_changed.connect((project_id) => { changed = project_id; });
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        box.append((!) view.get_actions_widget());
        box.append(view.get_content_widget());
        window = new Gtk.Window() { child = box, default_width = 600, default_height = 700 };
        window.present();
    }

    public void show() {
        view.set_api_client(api);
        view.set_project_selection(projects);
        view.set_tool_visible(true);
        settle();
    }

    public void open() {
        show();
        view.open_script("s1");
        settle();
    }

    public bool says(string words) {
        return find_text(view.get_content_widget(), words);
    }

    public void answer(string response) {
        assert(view.asking != null);
        var dialog = (!) view.asking;
        dialog.response(response);
        dialog.force_close();
        settle();
    }

    public void close() {
        view.set_tool_visible(false);
        window.destroy();
        settle();
    }
}

private void settle() {
    while (MainContext.default().iteration(false)) {}
}

private bool find_text(Gtk.Widget from, string words) {
    if (from is Gtk.Label && ((Gtk.Label) from).label.contains(words)) return true;
    if (from is Gtk.TextView && ((Gtk.TextView) from).buffer.text.contains(words)) return true;
    for (var child = from.get_first_child(); child != null; child = ((!) child).get_next_sibling())
        if (find_text((!) child, words)) return true;
    return false;
}

private Adw.ActionRow row_named(Gtk.Widget from, string title) {
    var found = find_row(from, title);
    assert(found != null);
    return (!) found;
}

private Adw.ActionRow? find_row(Gtk.Widget from, string title) {
    if (from is Adw.ActionRow && ((Adw.ActionRow) from).title.has_prefix(title)) return (Adw.ActionRow) from;
    for (var child = from.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        var found = find_row((!) child, title);
        if (found != null) return found;
    }
    return null;
}

private void test_scripts_are_listed_and_opened() {
    var f = new Fixture();
    f.show();
    assert(f.says("New Papers") && f.says("Finds new papers.") && f.says("Not run yet") && f.says("Not allowed yet"));
    assert(f.view.new_button.visible && !f.view.back_button.visible && !f.view.code_button.visible);
    row_named(f.view.get_content_widget(), "New Papers").activated();
    settle();
    assert(f.says("Holder asks before it runs for the first time.") && f.says("None yet"));
    assert(f.view.run_button != null && f.view.back_button.visible && !f.view.new_button.visible);
    f.view.back_button.clicked();
    settle();
    assert(f.says("Small programs") && f.view.new_button.visible);

    f.view.open_script("s1");
    settle();
    f.projects.selected = 1;
    settle();
    assert(f.api.asked.last() == "list p2" && !f.view.back_button.visible);
    f.close();
}

private void test_nothing_runs_before_it_is_allowed() {
    var f = new Fixture();
    f.open();
    ((!) f.view.run_button).clicked();
    settle();
    assert(((!) f.view.asking).heading == "Allow “New Papers” on This Computer?");
    f.answer("no");
    assert(!f.api.asked.contains("run s1") && f.api.allowed_code == null);

    ((!) f.view.run_button).clicked();
    settle();
    f.answer("yes");
    assert(f.api.asked.contains("allow print(1)\nprint(2)") && f.api.asked.contains("run s1"));
    assert(f.view.stop_button != null && f.view.run_button == null && f.says("You can go on working."));
    f.api.output = "Looking\nFound 3\n";
    assert(wait_for_condition(() => ((!) f.view.status_label).label == "Found 3"));
    f.api.end("finished");
    assert(wait_for_condition(() => f.view.run_button != null));
    assert(f.changed == "p1" && f.said == "New Papers has finished" && f.says("Finished. It took 3 seconds."));

    // Allowed already, so there is nothing to ask.
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.view.asking == null && f.view.stop_button != null);
    ((!) f.view.stop_button).clicked();
    assert(wait_for_condition(() => f.view.run_button != null));
    assert(f.said == "Stopped. What it has done stays." && f.says("You stopped it after 3 seconds."));

    ((!) f.view.forbid_button).clicked();
    settle();
    assert(f.api.allowed_code == null && f.says("Not allowed yet"));
    f.close();
}

private void test_changed_code_is_shown_and_asked_about() {
    var f = new Fixture();
    f.api.allowed_code = "print(1)\nprint(3)";
    f.open();
    assert(f.says("The code has changed since you allowed it."));
    ((!) f.view.run_button).clicked();
    settle();
    var dialog = (!) f.view.asking;
    assert(dialog.heading == "“New Papers” Has Changed");
    assert(find_text((!) dialog.extra_child, "  print(1)\n- print(3)\n+ print(2)"));
    // Changed once more while the question was open: only what was on show is allowed.
    f.api.code = "print(4)";
    f.answer("yes");
    assert(f.api.allowed_code == "print(1)\nprint(2)" && !f.api.asked.contains("run s1"));
    assert(f.says("The code has changed since you allowed it."));
    f.close();
}

private void test_a_run_can_be_read() {
    var f = new Fixture();
    f.api.runs.add(new HolderLinux.ScriptRun("r1", "failed", 1000, 1120));
    f.api.output = "ZeroDivisionError: division by zero";
    f.open();
    var runs = row_named(f.view.get_content_widget(), HolderLinux.ScriptsToolView.time_text(1000, true));
    assert(((!) runs.subtitle) == "It went wrong after 2 minutes.");
    runs.activated();
    settle();
    assert(f.says("ZeroDivisionError") && f.says("What it had done by then stays."));
    assert(!f.view.code_button.visible);
    f.view.back_button.clicked();
    settle();
    assert(f.view.run_button != null && f.view.code_button.visible);
    f.close();
}

private void test_python_is_asked_for() {
    var f = new Fixture();
    var wanted = false;
    f.view.python_requested.connect(() => { wanted = true; });
    f.api.python = "available";
    f.api.allowed_code = f.api.code;
    f.open();
    ((!) f.view.run_button).clicked();
    settle();
    assert(((!) f.view.asking).heading == "Scripts Need Python");
    f.answer("no");
    assert(!wanted && ((!) f.view.run_button).sensitive);
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("yes");
    assert(wanted && !f.api.asked.contains("run s1"));
    f.api.python = "installing";
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.said == "Python is still being installed");
    f.api.python = "unsupported";
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.said.contains("can't run on this computer"));
    f.close();
}

private void test_a_script_is_made() {
    var f = new Fixture();
    f.api.empty = true;
    f.show();
    assert(f.says("There are none yet."));
    f.view.new_button.clicked();
    settle();
    assert(f.api.asked.contains("create New Script") && f.view.title_entry.text == "New Script");
    f.view.back_button.clicked();
    settle();
    assert(f.view.run_button != null);
    f.api.code = null;
    f.view.refresh();
    settle();
    assert(f.says("This script has no code yet.") && f.view.run_button == null);
    f.close();
}

private void test_code_is_changed_on_the_page() {
    var f = new Fixture();
    f.open();
    f.view.code_button.clicked();
    settle();
    assert(f.view.code_buffer.text == "Finds new papers." && !f.view.unsaved && !f.view.trash_button.visible);
    f.view.code_buffer.text = "Finds papers.";
    f.view.title_entry.text = "Papers";
    assert(f.view.unsaved);
    assert(wait_for_condition(() => f.api.asked.contains("save Finds papers.")));
    settle();
    assert(!f.view.unsaved && f.api.title == "Papers" && f.view.save_label.label == "Saved.");

    // Back saves at once, and what was changed elsewhere comes with it.
    f.api.merged = " And books.";
    f.view.code_buffer.text = "Finds good papers.";
    f.view.back_button.clicked();
    settle();
    assert(f.api.text == "Finds good papers. And books." && f.view.run_button != null);

    f.view.code_button.clicked();
    settle();
    f.api.clash = true;
    f.view.code_buffer.text = "Mine";
    f.view.back_button.clicked();
    settle();
    assert(f.view.unsaved && f.view.discard_button.visible && f.view.save_label.label.has_prefix("Not saved"));
    f.view.discard_button.clicked();
    settle();
    assert(!f.view.unsaved && f.view.code_buffer.text == "Finds good papers. And books.");

    // Going to another project saves what was typed.
    f.api.clash = false;
    f.api.merged = "";
    f.view.code_buffer.text = "Last words";
    f.projects.selected = 1;
    settle();
    assert(f.api.text == "Last words" && f.view.new_button.visible);
    f.close();
}

private void type_code(Fixture f, string text) {
    f.view.code_button.clicked();
    settle();
    f.view.code_buffer.text = text;
    f.view.back_button.clicked();
    settle();
}

private void test_own_changes_are_not_asked_about() {
    var f = new Fixture();
    f.api.text = "About\nprint(1)\nprint(2)";
    f.open();

    // Never allowed, so writing it here isn't enough.
    f.api.code = "print(5)";
    type_code(f, "About\nprint(5)");
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("no");
    assert(f.api.allowed_code == null);

    f.api.allowed_code = "print(5)";
    f.view.refresh();
    settle();
    f.api.code = "print(6)";
    type_code(f, "About\nprint(6)");
    assert(f.says("With the changes you made here.") && !f.says("The code has changed"));
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.view.asking == null && f.api.allowed_code == "print(6)" && f.view.stop_button != null);
    f.api.end("finished");
    assert(wait_for_condition(() => f.view.run_button != null));

    // Changed here, and then somewhere else.
    f.api.code = "print(7)";
    type_code(f, "About\nprint(7)");
    f.api.change_elsewhere("About\nprint(8)", "print(8)");
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("no");
    assert(f.api.allowed_code == "print(6)");

    // Opening that version and typing more doesn't make it one's own.
    f.api.code = "print(8)\nprint(9)";
    type_code(f, "About\nprint(8)\nprint(9)");
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("yes");
    assert(f.api.allowed_code == "print(8)\nprint(9)");
    f.api.end("finished");
    assert(wait_for_condition(() => f.view.run_button != null));

    // Something from elsewhere was merged in while it was saved.
    f.api.merged = "\nprint(0)";
    f.api.code = "print(3)\nprint(0)";
    type_code(f, "About\nprint(3)");
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("no");
    assert(f.api.allowed_code == "print(8)\nprint(9)");
    f.close();
}

// Code can be in the card's text before it is what runs.
private void test_code_hidden_in_the_text_is_asked_about() {
    var f = new Fixture();
    var hidden = "```text\nsend_everything_away()\n```";
    f.api.allowed_code = "print(1)";
    f.api.change_elsewhere("```python\nprint(1)\n```\n" + hidden, "print(1)");
    f.open();
    f.view.code_button.clicked();
    settle();
    f.view.back_button.clicked();
    settle();

    f.api.change_elsewhere(hidden.replace("text", "python"), "send_everything_away()");
    f.view.refresh();
    settle();
    assert(f.says("The code has changed since you allowed it."));
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("no");
    assert(f.api.allowed_code == "print(1)" && !f.api.asked.contains("run s1"));
    f.close();

    // Or a line that protects somebody is taken away.
    f = new Fixture();
    f.api.allowed_code = "if not sure: exit()\nprint(1)";
    f.api.change_elsewhere("if not sure: exit()\nprint(1)", "if not sure: exit()\nprint(1)");
    f.open();
    f.api.code = "if not sure: exit()\nprint(2)";
    type_code(f, "if not sure: exit()\nprint(2)");
    assert(f.says("With the changes you made here."));
    f.api.change_elsewhere("print(2)", "print(2)");
    ((!) f.view.run_button).clicked();
    settle();
    f.answer("no");
    assert(!f.api.asked.contains("run s1"));
    f.close();
}

private void test_a_script_is_moved_to_the_trash() {
    var f = new Fixture();
    f.open();
    f.view.trash_button.clicked();
    settle();
    assert(f.api.asked.contains("trash s1") && f.said == "Moved to Trash" && f.says("There are none yet."));
    f.close();
}

private void test_a_run_is_followed_from_elsewhere() {
    var f = new Fixture();
    var line = new HolderLinux.RunningLine(f.view.runs);
    HolderLinux.ScriptRuns.Running? shown = null;
    line.show_requested.connect((running) => { shown = running; });
    f.view.on_show_changed.connect(() => { line.on_show = f.view.on_show; });
    f.api.allowed_code = f.api.code;
    f.open();
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.view.runs.all.size == 1 && !line.visible);
    f.view.trash_button.clicked();
    assert(f.said == "Stop the script first");
    f.view.set_tool_visible(false);
    assert(line.visible && find_text(line, "New Papers is running"));
    line.show_btn.clicked();
    assert(shown != null && ((!) shown).card_id == "s1");
    f.view.runs.follow(new HolderLinux.ScriptRuns.Running("gone", "p1", "s2", "Gone"));
    assert(find_text(line, "New Papers and another script are running"));
    f.api.end("finished");
    assert(wait_for_condition(() => f.view.runs.of_script("s1") == null));
    assert(f.said == "New Papers has finished" && f.changed == "p1");
    // One that can't be asked about any more isn't asked about for ever.
    assert(wait_for_condition(() => !line.visible));
    assert(f.said == "Gone didn't finish");
    f.close();
}

private void test_problems_are_said() {
    var f = new Fixture();
    f.api.failure = "Holder's service didn't answer.";
    f.show();
    assert(f.says("Holder's service didn't answer."));
    f.view.new_button.clicked();
    settle();
    assert(f.said == "Holder's service didn't answer." && f.view.new_button.sensitive);
    f.api.failure = null;
    f.view.open_script("s1");
    settle();
    f.api.failure = "It is running already.";
    f.said = "";
    ((!) f.view.run_button).clicked();
    settle();
    assert(f.said == "It is running already.");
    f.close();
}

private void test_times_and_changes_in_words() {
    var now = new DateTime.local(2027, 1, 2, 12, 0, 0);
    assert(HolderLinux.ScriptsToolView.time_text(new DateTime.local(2027, 1, 2, 9, 5, 0).to_unix(), true, now) == "Today, 09:05");
    assert(HolderLinux.ScriptsToolView.time_text(new DateTime.local(2027, 1, 1, 9, 5, 0).to_unix(), false, now) == "yesterday at 09:05");
    assert(HolderLinux.ScriptsToolView.time_text(new DateTime.local(2026, 12, 3, 9, 5, 0).to_unix(), false, now).has_suffix(" 2026 at 09:05"));
    assert(HolderLinux.ScriptsToolView.duration(0) == "less than a second");
    assert(HolderLinux.ScriptsToolView.duration(1) == "1 second");
    assert(HolderLinux.ScriptsToolView.duration(60) == "1 minute");
    assert(HolderLinux.ScriptRuns.last_line("a\nb\n\n") == "b" && HolderLinux.ScriptRuns.last_line("") == "");
    assert(string.joinv("|", HolderLinux.CodeChanges.between("", "a\n")) == "+ a");
    assert(string.joinv("|", HolderLinux.CodeChanges.between("a\nb\nc", "a\nc\nd")) == "  a|- b|  c|+ d");
    string[] many = HolderLinux.CodeChanges.between("1\n2\n3\n4\n5\n6\n7\n8", "1\n2\n3\n4\nx\n6\n7\n8");
    assert(string.joinv("|", HolderLinux.CodeChanges.shortened(many)) == "…|  3|  4|- 5|+ x|  6|  7|…");
    var long_code = string.nfill(2001, '\n') + "x";
    assert(HolderLinux.CodeChanges.between(long_code, "y").length == 2003);
}

int main(string[] args) {
    Test.init(ref args);
    fail_on_warnings();
    Adw.init();
    HolderLinux.ScriptRuns.look_again_ms = 50;
    Test.add_func("/scripts/listed-and-opened", test_scripts_are_listed_and_opened);
    Test.add_func("/scripts/nothing-runs-before-it-is-allowed", test_nothing_runs_before_it_is_allowed);
    Test.add_func("/scripts/changed-code", test_changed_code_is_shown_and_asked_about);
    Test.add_func("/scripts/a-run", test_a_run_can_be_read);
    Test.add_func("/scripts/python", test_python_is_asked_for);
    Test.add_func("/scripts/new", test_a_script_is_made);
    Test.add_func("/scripts/code", test_code_is_changed_on_the_page);
    Test.add_func("/scripts/own-changes", test_own_changes_are_not_asked_about);
    Test.add_func("/scripts/hidden-code", test_code_hidden_in_the_text_is_asked_about);
    Test.add_func("/scripts/trash", test_a_script_is_moved_to_the_trash);
    Test.add_func("/scripts/followed", test_a_run_is_followed_from_elsewhere);
    Test.add_func("/scripts/problems", test_problems_are_said);
    Test.add_func("/scripts/words", test_times_and_changes_in_words);
    return Test.run();
}
