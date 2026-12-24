namespace HolderLinux {

// For a device request that reached the owner some other way, as a file or as text: reads it, and
// asks whose device it is. GitHub can't say, and removing a person removes only what is theirs.
public class SentRequestSection : Object {
    private const int64 MAX_BYTES = 65536;

    private IFilePicker file_picker;
    private IGitHubSharingApi? github;
    private string project_id = "";
    private Gee.ArrayList<GitHubContributor> people = new Gee.ArrayList<GitHubContributor>();
    private GitHubSentRequest? found;
    private bool reading = false;
    private bool busy = false;
    private uint generation = 0;

    private Gtk.Button open_btn;
    private Gtk.Box form;
    private Gtk.TextView text_view;
    private Gtk.Button file_btn;
    private Gtk.Button read_btn;
    private Gtk.Box found_box;
    private Gtk.Label found_label;
    private Gtk.DropDown whose;
    private Gtk.Button add_btn;
    private Gtk.Label note;

    public Gtk.Widget widget { get; private set; }

    // For the account with this ID, or 0 for nobody on GitHub.
    public signal void add_requested(GitHubSentRequest request, int64 account_id);

    public SentRequestSection(IFilePicker? file_picker = null) {
        this.file_picker = file_picker ?? new GtkFilePicker();
        widget = build_ui();
        show_people();
        render();
    }

    // Another project, or none: what was typed for the last one is left behind.
    public void set_project(IGitHubSharingApi? github, string project_id) {
        this.github = github;
        this.project_id = project_id;
        form.set_visible(false);
        clear();
    }

    public void set_people(Gee.ArrayList<GitHubContributor> members) {
        var same = people.size == members.size;
        for (int i = 0; same && i < members.size; i++) {
            same = people[i].account_id == members[i].account_id;
        }
        if (same) return; // so that a choice is kept while the list is read again
        people.clear();
        people.add_all(members);
        show_people();
    }

    public void set_busy(bool busy) {
        this.busy = busy;
        render();
    }

    public void clear() {
        text_view.get_buffer().set_text("");
        forget("");
    }

    internal async void read() {
        var client = github;
        var text = typed();
        if (reading || client == null || text.strip() == "") return;
        forget("");
        var current = generation;
        reading = true;
        render();
        GitHubSentRequest? answer = null;
        var problem = "";
        try {
            answer = yield ((!) client).read_github_sent_request(project_id, text);
        } catch (Error e) {
            problem = e.message;
        }
        if (current != generation) return;
        reading = false;
        found = answer;
        note.set_text(problem);
        render();
    }

    internal async void open_file() {
        var window = widget.get_root() as Gtk.Window;
        if (window == null) return;
        var current = generation;
        var text = "";
        try {
            var chosen = yield file_picker.pick_file((!) window, "Open device request", false);
            if (chosen == null || current != generation) return;
            var info = yield ((!) chosen).query_info_async(FileAttribute.STANDARD_SIZE, FileQueryInfoFlags.NONE);
            uint8[] bytes = {};
            if (info.get_size() <= MAX_BYTES) {
                yield ((!) chosen).load_contents_async(null, out bytes, null);
            }
            text = ((string) bytes).make_valid();
            if (current != generation) return;
            if (bytes.length == 0) {
                forget("That file isn't a device request.");
                return;
            }
        } catch (Gtk.DialogError.DISMISSED e) {
            return;
        } catch (IOError.CANCELLED e) {
            return;
        } catch (Error e) {
            if (current == generation) forget("Couldn't open the file: %s".printf(e.message));
            return;
        }
        text_view.get_buffer().set_text(text);
        yield read();
    }

    private string typed() {
        Gtk.TextIter start, end;
        text_view.get_buffer().get_bounds(out start, out end);
        return text_view.get_buffer().get_text(start, end, false);
    }

    private void forget(string message) {
        generation++;
        reading = false;
        found = null;
        whose.set_selected(0);
        note.set_text(message);
        render();
    }

    private void show_people() {
        var names = new Gtk.StringList(null);
        names.append("Choose whose device it is");
        foreach (var person in people) names.append(person.login);
        names.append("Nobody listed here");
        whose.set_model(names);
        whose.set_selected(0);
    }

    private void on_add() {
        var chosen = (int) whose.get_selected();
        if (found == null || chosen < 1) return;
        add_requested((!) found, chosen <= people.size ? people[chosen - 1].account_id : 0);
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        open_btn = new Gtk.Button.with_label("Add from a request you were sent") { halign = Gtk.Align.START };
        open_btn.clicked.connect(() => {
            form.set_visible(!form.get_visible());
            clear();
        });
        root.append(open_btn);

        form = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) { visible = false };
        var explanation = new Gtk.Label("Paste the request, or open the file you were sent.") { xalign = 0.0f, wrap = true };
        explanation.add_css_class("dim-label");
        form.append(explanation);
        text_view = new Gtk.TextView() { wrap_mode = Gtk.WrapMode.WORD_CHAR, accepts_tab = false };
        text_view.update_property(Gtk.AccessibleProperty.LABEL, "Device request", -1);
        text_view.get_buffer().changed.connect(() => { forget(""); });
        var scroll = new Gtk.ScrolledWindow() { min_content_height = 90, max_content_height = 90, has_frame = true };
        scroll.set_child(text_view);
        form.append(scroll);
        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        file_btn = new Gtk.Button.with_label("Open file…");
        file_btn.clicked.connect(() => { open_file.begin(); });
        actions.append(file_btn);
        read_btn = new Gtk.Button.with_label("Read request");
        read_btn.clicked.connect(() => { read.begin(); });
        actions.append(read_btn);
        form.append(actions);

        found_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        found_label = new Gtk.Label("") {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
        };
        found_box.append(found_label);
        whose = new Gtk.DropDown(null, null) { halign = Gtk.Align.START };
        whose.update_property(Gtk.AccessibleProperty.LABEL, "Whose device it is", -1);
        whose.notify["selected"].connect(() => { render(); });
        found_box.append(whose);
        add_btn = new Gtk.Button.with_label("Add device") { halign = Gtk.Align.START };
        add_btn.add_css_class("suggested-action");
        add_btn.clicked.connect(() => { on_add(); });
        found_box.append(add_btn);
        form.append(found_box);
        note = new Gtk.Label("") { xalign = 0.0f, wrap = true };
        form.append(note);
        root.append(form);
        return root;
    }

    private void render() {
        if (note == null) return; // still being built
        file_btn.set_sensitive(!reading && !busy);
        read_btn.set_sensitive(!reading && !busy && typed().strip() != "");
        found_box.set_visible(found != null);
        if (found != null) {
            found_label.set_text("%s\n%s\nCompare this code with the one on the device. It will be able to read and change this project.".printf(
                ((!) found).device_name != "" ? ((!) found).device_name : "A device without a name",
                ((!) found).key_fingerprint));
        }
        whose.set_sensitive(!busy);
        add_btn.set_sensitive(!busy && whose.get_selected() > 0);
        note.set_visible(note.get_text() != "");
    }
}

}
