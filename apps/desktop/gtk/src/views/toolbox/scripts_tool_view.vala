namespace HolderLinux {

// A project's scripts: the list, one script with its runs, its code, and one run.
public class ScriptsToolView : Object, IToolShellAdapter {
    private const uint SAVE_PAUSE_MILLISECONDS = 800;
    private const string ID = "holder-id";
    private const string STARTER = "Says what the script does.\n\n" +
        "```python\n" +
        "from holder import Holder\n\n" +
        "with Holder() as holder:\n" +
        "    project = holder.projects.get(PROJECT)\n" +
        "    for card in project.cards:\n" +
        "        print(card.title)\n" +
        "```\n";

    private IScriptsApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ulong project_selection_handler_id = 0;
    private Gtk.Box root; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box actions; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool tool_visible = false;
    // What is on show. An answer to an earlier question no longer counts.
    private uint generation = 0;
    private uint autosave = 0;
    private bool saving = false;
    private bool filling = false;
    private string? shown_script;
    private ScriptDetails? details;
    private CardDetail? editing; // as last saved
    // The saved version of each script that was allowed, and changed only here since. Its code needs no new
    // question: who typed it has read it. Any other version does, whatever is different in it. By card, and only
    // until Holder closes.
    private Gee.HashMap<string, string> own_revisions = new Gee.HashMap<string, string>();
    private string? shown_project;
    private string? shown_run;

    internal Gtk.Button new_button { get; private set; }
    internal Gtk.Button back_button { get; private set; }
    internal Gtk.Button code_button { get; private set; }
    internal Gtk.Button trash_button { get; private set; }
    internal Gtk.Button discard_button { get; private set; }
    internal Gtk.Entry title_entry { get; private set; }
    internal Gtk.Label save_label { get; private set; }
    // The card's text, while its code is on show.
    public GtkSource.Buffer code_buffer { get; private set; }
    public ScriptRuns runs { get; private set; default = new ScriptRuns(); }
    // The script whose page is open.
    public string? on_show { get { return tool_visible ? shown_script : null; } }
    internal Gtk.Button? run_button { get; private set; }
    internal Gtk.Button? stop_button { get; private set; }
    internal Gtk.Button? forbid_button { get; private set; }
    internal Gtk.Label? status_label { get; private set; }
    internal Adw.AlertDialog? asking;

    public string tool_id { owned get { return "scripts"; } }
    public string tool_label { owned get { return "Scripts"; } }

    public signal void toast_requested(string message);
    public signal void on_show_changed();
    // A script has ended, and may have changed any of the project's cards.
    public signal void cards_changed(string project_id);
    // Somebody wants Python installed.
    public signal void python_requested();

    public ScriptsToolView() {
        root = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) { margin_top = 6, margin_bottom = 12 };
        actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        back_button = new Gtk.Button.from_icon_name("go-previous-symbolic") { tooltip_text = "Back" };
        back_button.update_property(Gtk.AccessibleProperty.LABEL, "Back", -1);
        back_button.clicked.connect(go_back);
        new_button = new Gtk.Button.with_label("New Script");
        new_button.clicked.connect(() => { create_script.begin(); });
        code_button = new Gtk.Button.with_label("Show Code");
        code_button.clicked.connect(() => { show_code.begin(); });
        trash_button = new Gtk.Button.with_label("Move to Trash");
        trash_button.clicked.connect(() => { move_to_trash.begin(); });
        discard_button = new Gtk.Button.with_label("Discard My Changes") { visible = false };
        discard_button.clicked.connect(() => {
            stop_editing();
            show_code.begin();
        });
        save_label = new Gtk.Label("") { xalign = 0.0f, hexpand = true, wrap = true };
        save_label.add_css_class("dim-label");
        title_entry = new Gtk.Entry() { placeholder_text = "Title" };
        title_entry.update_property(Gtk.AccessibleProperty.LABEL, "Title", -1);
        title_entry.changed.connect(on_typed);
        code_buffer = new GtkSource.Buffer(null);
        MarkdownHighlighting.apply(code_buffer);
        CodeBlockColours.attach(code_buffer);
        code_buffer.changed.connect(on_typed);
        runs.changed.connect(on_runs_changed);
        runs.ended.connect(on_run_ended);
        actions.append(back_button);
        actions.append(new_button);
        actions.append(code_button);
        actions.append(trash_button);
        actions.append(save_label);
        actions.append(discard_button);
        show_actions();
    }

    public Gtk.Widget get_content_widget() {
        return root;
    }

    public Gtk.Widget? get_actions_widget() {
        return actions;
    }

    public void set_api_client(IScriptsApi? backend) {
        api = backend;
        runs.set_api_client(backend);
        start_over();
    }

    public void set_project_selection(Gtk.SingleSelection? selection) {
        if (project_selection != null && project_selection_handler_id != 0)
            ((!) project_selection).disconnect(project_selection_handler_id);
        project_selection_handler_id = 0;
        project_selection = selection;
        if (selection != null) project_selection_handler_id = ((!) selection).notify["selected"].connect(() => {
            if (selected_project_id() != shown_project) start_over();
        });
        start_over();
    }

    public void set_tool_visible(bool visible) {
        if (tool_visible == visible) return;
        tool_visible = visible;
        if (visible) {
            refresh();
        } else {
            forget_questions();
            save_code.begin();
        }
        on_show_changed();
    }

    // What is on show, read again: a card may have been changed in the meantime.
    public void refresh() {
        // What somebody is writing stays as it is.
        if (!tool_visible || editing != null) return;
        if (shown_run != null) load_run.begin((!) shown_run);
        else if (shown_script != null) load_script.begin((!) shown_script);
        else load_list.begin();
    }

    private void start_over() {
        forget_questions();
        save_code.begin();
        stop_editing();
        shown_project = selected_project_id();
        shown_script = null;
        shown_run = null;
        details = null;
        clear();
        show_actions();
        refresh();
    }

    private void forget_questions() {
        generation++;
    }

    private string? selected_project_id() {
        var project = project_selection != null ? ((!) project_selection).get_selected_item() as Project : null;
        return project != null ? ((!) project).project_id : null;
    }

    private void show_actions() {
        back_button.visible = shown_script != null;
        code_button.visible = shown_script != null && shown_run == null && editing == null;
        trash_button.visible = code_button.visible;
        save_label.visible = editing != null;
        new_button.visible = shown_script == null;
        new_button.sensitive = api != null && shown_project != null;
        on_show_changed();
    }

    private void clear() {
        for (var child = root.get_first_child(); child != null; child = root.get_first_child()) root.remove((!) child);
        run_button = null;
        stop_button = null;
        forbid_button = null;
        status_label = null;
    }

    private void go_back() {
        if (editing != null) {
            leave_code.begin();
            return;
        }
        forget_questions();
        if (shown_run != null) shown_run = null;
        else shown_script = null;
        clear();
        show_actions();
        refresh();
    }

    private void show_problem(string message) {
        clear();
        root.append(text(message, "dim-label"));
    }

    private static Gtk.Label text(string words, string? style = null) {
        var label = new Gtk.Label(words) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        if (style != null) label.add_css_class((!) style);
        return label;
    }

    private static Adw.ActionRow row(string title, string subtitle) {
        return new Adw.ActionRow() { use_markup = false, title = title, subtitle = subtitle };
    }

    // The list

    private async void load_list() {
        var project = shown_project;
        if (api == null || project == null) {
            show_problem("Choose a project to see its scripts.");
            return;
        }
        var asked = ++generation;
        try {
            var scripts = yield ((!) api).list_scripts((!) project);
            if (asked != generation) return;
            show_list(scripts);
        } catch (Error e) {
            if (asked == generation) show_problem(e.message);
        }
    }

    private void show_list(Gee.ArrayList<ScriptSummary> scripts) {
        clear();
        root.append(text(scripts.size > 0
            ? "Small programs that work with the cards in this project."
            : "Scripts are small programs that work with the cards in this project. There are none yet.", "dim-label"));
        if (scripts.size == 0) return;
        var group = new Adw.PreferencesGroup();
        foreach (var script in scripts) {
            var last = script.last_run;
            var when = "Not run yet on this computer.";
            if (last != null && ((!) last).running) when = "Running now.";
            else if (last != null) when = "Last run %s.".printf(time_text(((!) last).started_at, false));
            var item = row(script.title, script.description == "" ? when : "%s\n%s".printf(script.description, when));
            item.subtitle_lines = 3;
            if (script.permission != "allowed" && !is_own(script)) {
                var note = new Gtk.Label(script.permission == "changed" ? "Changed" : "Not allowed yet");
                note.add_css_class("dim-label");
                item.add_suffix(note);
            }
            make_open(item, script.card_id);
            item.activated.connect(on_script_activated);
            group.add(item);
        }
        root.append(group);
    }

    // The rows belong to this view, so what they call is a method, and not a closure that holds it.
    private static void make_open(Adw.ActionRow item, string id) {
        item.set_data<string>(ID, id);
        item.add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic"));
        item.activatable = true;
    }

    private void on_script_activated(Adw.ActionRow item) {
        open_script(item.get_data<string>(ID));
    }

    private void on_run_activated(Adw.ActionRow item) {
        forget_questions();
        shown_run = item.get_data<string>(ID);
        clear();
        show_actions();
        refresh();
    }

    public void open_script(string card_id) {
        forget_questions();
        save_code.begin();
        stop_editing();
        shown_script = card_id;
        shown_run = null;
        details = null;
        clear();
        show_actions();
        refresh();
    }

    private async void create_script() {
        var project = shown_project;
        if (api == null || project == null) return;
        new_button.sensitive = false;
        try {
            var card_id = yield ((!) api).create_script((!) project, "New Script", STARTER);
            if (project == shown_project) {
                open_script(card_id);
                // To write it, which is what comes first.
                yield show_code();
            }
        } catch (Error e) {
            toast_requested(e.message);
        }
        show_actions();
    }

    // One script

    private async void load_script(string card_id) {
        var project = shown_project;
        if (api == null || project == null) return;
        var asked = ++generation;
        try {
            var found = yield ((!) api).get_script((!) project, card_id);
            if (asked == generation) show_script(found);
        } catch (Error e) {
            if (asked == generation) show_problem(e.message);
        }
    }

    private void show_script(ScriptDetails found) {
        clear();
        details = found;
        var script = found.script;
        if (found.runs.size > 0 && found.runs[0].running && shown_project != null)
            runs.follow(new ScriptRuns.Running(found.runs[0].run_id, (!) shown_project, script.card_id, script.title));
        var running = runs.of_script(script.card_id);
        root.append(text(script.title, "title-3"));
        if (script.description != "") root.append(text(script.description));
        if (found.code == null) {
            root.append(text("This script has no code yet. Press Show Code and write it between ```python and ```.", "dim-label"));
        } else {
            if (script.permission == "changed" && !is_own(script))
                root.append(text("The code has changed since you allowed it.", "dim-label"));
            root.append(running != null ? build_running((!) running) : build_run_button());
        }

        var here = new Adw.PreferencesGroup() { title = "On This Computer" };
        if (script.permission == "allowed" || (found.code != null && is_own(script))) {
            var allowed = row("Allowed", script.permission == "allowed"
                ? "You allowed this version %s.".printf(time_text(found.allowed_at, false))
                : "With the changes you made here.");
            forbid_button = new Gtk.Button.with_label("Stop Allowing") { valign = Gtk.Align.CENTER };
            ((!) forbid_button).clicked.connect(on_forbid);
            allowed.add_suffix((!) forbid_button);
            here.add(allowed);
        } else {
            here.add(row("Not allowed yet", script.permission == "changed"
                ? "Holder shows you what changed, and asks again." : "Holder asks before it runs for the first time."));
        }
        root.append(here);

        var past = new Adw.PreferencesGroup() { title = "Runs" };
        foreach (var run in found.runs) {
            var item = row(time_text(run.started_at, true), outcome(run));
            make_open(item, run.run_id);
            item.activated.connect(on_run_activated);
            past.add(item);
        }
        if (found.runs.size == 0) past.add(row("None yet", "What each run did will be listed here."));
        root.append(past);
    }

    private Gtk.Widget build_run_button() {
        run_button = new Gtk.Button.with_label("Run") { halign = Gtk.Align.START };
        ((!) run_button).add_css_class("suggested-action");
        ((!) run_button).add_css_class("pill");
        ((!) run_button).clicked.connect(on_run);
        return (!) run_button;
    }

    private Gtk.Widget build_running(ScriptRuns.Running running) {
        var words = new Gtk.Box(Gtk.Orientation.VERTICAL, 3) { hexpand = true, valign = Gtk.Align.CENTER };
        words.append(text("Running…", "heading"));
        status_label = new Gtk.Label(running.line == "" ? "You can go on working." : running.line) {
            xalign = 0.0f, ellipsize = Pango.EllipsizeMode.END
        };
        ((!) status_label).add_css_class("dim-label");
        words.append((!) status_label);
        stop_button = new Gtk.Button.with_label("Stop") { valign = Gtk.Align.CENTER };
        ((!) stop_button).clicked.connect(on_stop);
        var box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 12);
        box.append(new Gtk.Spinner() { spinning = true });
        box.append(words);
        box.append((!) stop_button);
        return box;
    }

    private void on_run() {
        start.begin(true);
    }

    private void on_stop() {
        stop.begin();
    }

    private void on_forbid() {
        forbid.begin();
    }

    // It is asked about when it isn't allowed as it is now, and only then.
    private async void start(bool may_ask) {
        var project = shown_project;
        if (api == null || project == null || details == null) return;
        var script = ((!) details).script;
        var asked = ++generation;
        if (run_button != null) ((!) run_button).sensitive = false;
        try {
            var installer = api as IScriptPythonApi;
            if (installer != null) {
                var python = yield ((!) installer).script_python(ScriptPythonRequest.READ);
                if (asked != generation) return;
                if (python.status != "installed") {
                    ask_for_python(python);
                    return;
                }
            }
            // As it is at this moment, on whichever device it was written.
            var now = yield ((!) api).get_script((!) project, script.card_id);
            if (asked != generation) return;
            if (now.code != null && is_own(now.script))
                now = yield ((!) api).allow_script((!) project, script.card_id, (!) now.code);
            if (asked != generation) return;
            if (now.script.permission != "allowed") {
                show_script(now);
                if (may_ask && now.code != null) ask_to_allow(now);
                return;
            }
            yield ((!) api).run_script((!) project, script.card_id);
        } catch (Error e) {
            if (asked != generation) return;
            toast_requested(e.message);
        }
        if (asked == generation) load_script.begin(script.card_id);
    }

    private async void stop() {
        var running = shown_script != null ? runs.of_script((!) shown_script) : null;
        if (api == null || running == null) return;
        if (stop_button != null) ((!) stop_button).sensitive = false;
        try {
            yield ((!) api).stop_script_run(((!) running).run_id);
        } catch (Error e) {
            if (stop_button != null) ((!) stop_button).sensitive = true;
            toast_requested(e.message);
        }
    }

    private async void forbid() {
        var project = shown_project;
        if (api == null || project == null || shown_script == null) return;
        var asked = ++generation;
        try {
            own_revisions.unset((!) shown_script);
            var now = yield ((!) api).forbid_script((!) project, (!) shown_script);
            if (asked == generation) show_script(now);
        } catch (Error e) {
            toast_requested(e.message);
            refresh();
        }
    }

    private void on_runs_changed() {
        var running = shown_script != null ? runs.of_script((!) shown_script) : null;
        if (running != null && status_label != null && ((!) running).line != "")
            ((!) status_label).label = ((!) running).line;
    }

    private void on_run_ended(ScriptRuns.Running running, string status) {
        if (status == "finished") toast_requested("%s has finished".printf(running.title));
        else if (status == "stopped") toast_requested("Stopped. What it has done stays.");
        else toast_requested("%s didn't finish".printf(running.title));
        cards_changed(running.project_id);
        // Somebody may be reading about another script, or an earlier run.
        if (shown_run == null && (shown_script == null || shown_script == running.card_id)) refresh();
    }

    private async void move_to_trash() {
        var project = shown_project;
        var card_id = shown_script;
        if (api == null || project == null || card_id == null) return;
        if (runs.of_script((!) card_id) != null) {
            toast_requested("Stop the script first");
            return;
        }
        try {
            yield ((!) api).trash_script((!) project, (!) card_id);
            toast_requested("Moved to Trash");
            if (shown_script == card_id) go_back();
        } catch (Error e) {
            toast_requested(e.message);
        }
    }

    // Its code

    private async void show_code() {
        var project = shown_project;
        if (api == null || project == null || shown_script == null) return;
        var asked = ++generation;
        try {
            var card = yield ((!) api).read_script_card((!) project, (!) shown_script);
            if (asked != generation) return;
            clear();
            editing = card;
            var known = details;
            if (known != null && ((!) known).script.card_id == card.card_id
                && ((!) known).script.permission == "allowed" && card.revision != ""
                && ((!) known).script.revision == card.revision)
                own_revisions.set(card.card_id, card.revision);
            else if (own_revisions.get(card.card_id) != card.revision)
                own_revisions.unset(card.card_id);
            fill(card);
            save_label.label = "Saved as you type.";
            discard_button.visible = false;
            var view = new GtkSource.View.with_buffer(code_buffer) {
                show_line_numbers = true, wrap_mode = Gtk.WrapMode.WORD_CHAR, top_margin = 6, bottom_margin = 6,
                vexpand = true, auto_indent = true, insert_spaces_instead_of_tabs = true, tab_width = 4
            };
            view.update_property(Gtk.AccessibleProperty.LABEL, "The script's description and code", -1);
            WindowsMonospace.apply(view);
            root.append(title_entry);
            root.append(view);
            show_actions();
            view.grab_focus();
        } catch (Error e) {
            if (asked == generation) toast_requested(e.message);
        }
    }

    private void fill(CardDetail card) {
        filling = true;
        if (title_entry.text != card.title) title_entry.text = card.title;
        if (code_buffer.text != card.content) {
            var at = code_buffer.cursor_position;
            code_buffer.text = card.content;
            Gtk.TextIter place;
            code_buffer.get_iter_at_offset(out place, int.min(at, code_buffer.get_char_count()));
            code_buffer.place_cursor(place);
        }
        filling = false;
    }

    // Typed, and not saved yet.
    public bool unsaved {
        get {
            return editing != null
                && (code_buffer.text != ((!) editing).content || typed_title((!) editing) != ((!) editing).title);
        }
    }

    private string typed_title(CardDetail card) {
        var typed = title_entry.text.strip();
        return typed == "" ? card.title : typed;
    }

    private void on_typed() {
        if (filling || editing == null) return;
        if (autosave != 0) Source.remove(autosave);
        autosave = Timeout.add(SAVE_PAUSE_MILLISECONDS, () => {
            autosave = 0;
            save_code.begin();
            return Source.REMOVE;
        });
    }

    // Allowed before, and everything that differs was typed here.
    private bool is_own(ScriptSummary script) {
        return script.permission == "changed" && script.revision != ""
            && own_revisions.get(script.card_id) == script.revision;
    }

    // False when something typed couldn't be saved.
    public async bool save_code() {
        if (autosave != 0) Source.remove(autosave);
        autosave = 0;
        if (api == null || editing == null || !unsaved) return true;
        var card = (!) editing;
        var title = typed_title(card);
        var text = code_buffer.text;
        while (saving) {
            Timeout.add(20, save_code.callback);
            yield;
        }
        // Saved by the one before, in the meantime.
        if (editing != null && ((!) editing).card_id == card.card_id) card = (!) editing;
        if (card.title == title && card.content == text) return true;
        saving = true;
        try {
            var saved = yield ((!) api).save_script_card(card, title, text);
            saving = false;
            // What was merged in from elsewhere has to be asked about.
            if (saved.content != text) own_revisions.unset(card.card_id);
            else if (own_revisions.has_key(card.card_id)) own_revisions.set(card.card_id, saved.revision);
            if (editing == card) {
                // With changes merged in from elsewhere and more typed since, the next save starts from the
                // earlier version again, and so merges those changes once more.
                var typed_since = code_buffer.text != text || typed_title(card) != title;
                if (!typed_since || saved.content == text) editing = saved;
                if (!typed_since) fill(saved);
                save_label.label = "Saved.";
                discard_button.visible = false;
            }
            return true;
        } catch (ApiError.CONFLICT e) {
            saving = false;
            not_saved(card, "Not saved: this was changed somewhere else at the same time. Copy what you want to keep first.");
        } catch (Error e) {
            saving = false;
            not_saved(card, "Not saved: %s".printf(e.message));
        }
        return false;
    }

    private void not_saved(CardDetail card, string why) {
        if (editing == card) {
            save_label.label = why;
            discard_button.visible = true;
        } else {
            toast_requested(why);
        }
    }

    private async void leave_code() {
        if (!(yield save_code()) || editing == null) return;
        stop_editing();
        clear();
        show_actions();
        refresh();
    }

    private void stop_editing() {
        if (autosave != 0) Source.remove(autosave);
        autosave = 0;
        editing = null;
        discard_button.visible = false;
    }

    // One run

    private async void load_run(string run_id) {
        if (api == null) return;
        var asked = ++generation;
        try {
            var found = yield ((!) api).get_script_run(run_id);
            if (asked == generation) show_run(found);
        } catch (Error e) {
            if (asked == generation) show_problem(e.message);
        }
    }

    private void show_run(ScriptRunDetails found) {
        clear();
        root.append(text(time_text(found.run.started_at, true), "title-3"));
        root.append(text(outcome(found.run)));
        if (found.run.status == "stopped" || found.run.status == "failed" || found.run.status == "interrupted")
            root.append(text("What it had done by then stays.", "dim-label"));
        root.append(text("What It Said", "heading"));
        root.append(found.output == "" ? (Gtk.Widget) text("Nothing.", "dim-label") : code_view(found.output));
        root.append(new Gtk.Expander("The code that ran") { child = code_view(found.code) });
    }

    // Questions

    private void ask_to_allow(ScriptDetails found) {
        var script = found.script;
        var changed = found.allowed_code != null;
        var dialog = new Adw.AlertDialog(
            changed ? "“%s” Has Changed".printf(script.title)
                : "Allow “%s” on This Computer?".printf(script.title),
            (changed ? "You allowed an earlier version. This is what's different:"
                : "Once allowed, a script can do anything you can: read and change your cards and files, and use the " +
                  "internet. Only allow it if you trust where it came from."));
        var code = changed ? changes_scroller((!) found.allowed_code, (!) found.code) : code_scroller((!) found.code);
        dialog.extra_child = changed ? (Gtk.Widget) code : new Gtk.Expander("Read the code") { child = code };
        dialog.add_response("no", "Not Now");
        dialog.add_response("yes", "Allow and Run");
        dialog.set_response_appearance("yes", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("no");
        dialog.set_close_response("no");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            asking = null;
            if (response == "yes") allow_and_run.begin(script.card_id, (!) found.code);
        }));
        asking = dialog;
        dialog.present(root);
    }

    // Exactly the code that was on show.
    private async void allow_and_run(string card_id, string code) {
        var project = shown_project;
        if (api == null || project == null || card_id != shown_script) return;
        try {
            yield ((!) api).allow_script((!) project, card_id, code);
        } catch (Error e) {
            toast_requested(e.message);
            refresh();
            return;
        }
        if (card_id == shown_script) yield start(false);
    }

    private void ask_for_python(ScriptPythonState python) {
        if (run_button != null) ((!) run_button).sensitive = true;
        if (python.status == "unsupported") {
            toast_requested("Scripts can't run on this computer, as Holder has no Python for it");
            return;
        }
        if (python.status == "installing") {
            toast_requested("Python is still being installed");
            return;
        }
        var dialog = new Adw.AlertDialog("Scripts Need Python",
            ("Python is a free programming language. Holder uses it to run scripts.\n\n" +
             "It is a %s download. If you use Python for other things, nothing changes there.")
                .printf(GLib.format_size((uint64) python.download_bytes)));
        dialog.add_response("no", "Not Now");
        dialog.add_response("yes", "Install Python");
        dialog.set_response_appearance("yes", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("yes");
        dialog.set_close_response("no");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            asking = null;
            if (response == "yes") python_requested();
        }));
        asking = dialog;
        dialog.present(root);
    }

    // Words

    private static Gtk.Widget code_view(string code) {
        var view = new Gtk.TextView() {
            editable = false, cursor_visible = false, monospace = true, wrap_mode = Gtk.WrapMode.WORD_CHAR,
            left_margin = 9, right_margin = 9, top_margin = 9, bottom_margin = 9
        };
        view.buffer.text = code;
        view.add_css_class("card");
        return view;
    }

    private static Gtk.ScrolledWindow changes_scroller(string before, string after) {
        string[] changes = CodeChanges.shortened(CodeChanges.between(before, after));
        var scroller = code_scroller(string.joinv("\n", changes));
        var buffer = ((Gtk.TextView) scroller.get_child()).buffer;
        // Light enough to read black or white text on.
        var gone = buffer.create_tag(null, "paragraph-background", "rgba(224,27,36,0.2)");
        var added = buffer.create_tag(null, "paragraph-background", "rgba(46,194,126,0.25)");
        for (var i = 0; i < changes.length; i++) {
            if (!changes[i].has_prefix("- ") && !changes[i].has_prefix("+ ")) continue;
            Gtk.TextIter start;
            Gtk.TextIter end;
            buffer.get_iter_at_line(out start, i);
            end = start;
            end.forward_line();
            buffer.apply_tag(changes[i].has_prefix("- ") ? gone : added, start, end);
        }
        return scroller;
    }

    private static Gtk.ScrolledWindow code_scroller(string code) {
        return new Gtk.ScrolledWindow() {
            child = code_view(code), width_request = 460, min_content_height = 120, max_content_height = 320,
            propagate_natural_height = true, hscrollbar_policy = Gtk.PolicyType.NEVER
        };
    }

    internal static string outcome(ScriptRun run) {
        var took = run.ended_at > 0 ? duration(run.ended_at - run.started_at) : "";
        switch (run.status) {
        case "running":
            return "Running now.";
        case "finished":
            return "Finished. It took %s.".printf(took);
        case "stopped":
            return "You stopped it after %s.".printf(took);
        case "interrupted":
            return "It didn't finish, because Holder closed.";
        default:
            return "It went wrong after %s.".printf(took);
        }
    }

    internal static string duration(int64 seconds) {
        if (seconds < 1) return "less than a second";
        if (seconds < 60) return seconds == 1 ? "1 second" : "%d seconds".printf((int) seconds);
        var minutes = (int) ((seconds + 30) / 60);
        return minutes == 1 ? "1 minute" : "%d minutes".printf(minutes);
    }

    // At the start of a line, or in a sentence.
    internal static string time_text(int64 when, bool starts, DateTime? clock = null) {
        var now = clock ?? new DateTime.now_local();
        var then = new DateTime.from_unix_local(when);
        var at = then.format("%H:%M");
        var today = new DateTime.local(now.get_year(), now.get_month(), now.get_day_of_month(), 0, 0, 0);
        if (then.compare(today) >= 0) return (starts ? "Today, %s" : "today at %s").printf(at);
        if (then.compare(today.add_days(-1)) >= 0) return (starts ? "Yesterday, %s" : "yesterday at %s").printf(at);
        var day = then.format(then.get_year() == now.get_year() ? "%-e %B" : "%-e %B %Y");
        return (starts ? "%s, %s" : "on %s at %s").printf(day, at);
    }

    public ToolScopeSnapshot get_scope_snapshot(Project? selected_project, CardSummary? selected_card) {
        return ToolScopePresenter.snapshot(tool_id, tool_label, selected_project, selected_card);
    }

    public async bool navigate_to_projects_root(string? selected_project_id) {
        refresh();
        return true;
    }

    public async bool navigate_to_project_root(string project_id) {
        refresh();
        return true;
    }

    public async bool navigate_to_card(string card_id) {
        refresh();
        return true;
    }
}

}
