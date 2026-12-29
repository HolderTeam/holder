namespace HolderLinux {

// Keep this project safe: puts a project that's only on this device on a server, with GitHub or
// any other Git server. Nobody is invited; sharing is a separate step.
public class KeepSafeSection : Object {
    private const int SETUP_POLLS = 200;

    private IHolderApi? api;
    private IGitHubSharingApi? github;
    private GitSyncController controller;
    private IUriLauncher launcher;
    private ITextClipboard clipboard;
    private string? home_directory;
    private uint retry_ms;
    private uint setup_poll_ms;
    private Project? project;
    private uint generation = 0;
    private bool working = false;
    private string github_note = "";
    private string server_note = "";
    private string public_key = "";
    // What has to be put right on GitHub first, and whether that's being waited for.
    private GitHubSetupResult? setup_needed;
    private bool waiting_for_setup = false;
    // A server this device hasn't met, waiting for someone to say it's the right one.
    private ServerIdentity? stranger;

    internal GitHubAccountBox account_box;
    private Gtk.Label heading;
    private Gtk.Label explanation;
    private Gtk.Widget github_choice;
    private Gtk.Label github_label;
    internal Gtk.Button github_btn;
    private Gtk.Label github_status;
    internal Gtk.Button setup_btn;
    internal Gtk.Entry address_entry;
    private Gtk.Label key_label;
    private Gtk.Label key_text;
    internal Gtk.Button copy_key_btn;
    internal Gtk.Button make_key_btn;
    internal Gtk.Button server_btn;
    private Gtk.Label server_status;
    internal Gtk.Button trust_btn;

    public Gtk.Widget widget { get; private set; }

    public signal void toast_requested(string message);
    // The project now has a server. problem says why its first sync didn't finish; empty if it did.
    public signal void connected(Project project, bool pulled, string problem);

    public KeepSafeSection(GitSyncController controller,
                           IUriLauncher launcher,
                           ITextClipboard clipboard,
                           string? home_directory,
                           GitHubAccountBox? account_box = null,
                           uint retry_ms = SharedProjectSync.RETRY_MS,
                           uint setup_poll_ms = 3000) {
        this.controller = controller;
        this.launcher = launcher;
        this.clipboard = clipboard;
        this.home_directory = home_directory;
        this.retry_ms = retry_ms;
        this.setup_poll_ms = setup_poll_ms;
        this.account_box = account_box ?? new GitHubAccountBox(launcher);
        this.account_box.account_changed.connect(() => { render(); });
        widget = build_ui();
        render();
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        github = api as IGitHubSharingApi;
        account_box.set_api_client(github);
        start_over();
    }

    public void set_project(Project? selected) {
        var same = project?.project_id == selected?.project_id;
        project = selected;
        if (same) {
            render();
        } else {
            address_entry.set_text("");
            start_over();
        }
    }

    public async void refresh() {
        read_key();
        render();
        if (github != null) {
            yield account_box.refresh();
            render();
        }
    }

    private void start_over() {
        generation++;
        working = false;
        github_note = "";
        server_note = "";
        setup_needed = null;
        stranger = null;
        render();
    }

    internal async void keep_on_github() {
        if (working || project == null || api == null || github == null) {
            return;
        }
        var target = (!) project;
        var current = generation;
        working = true;
        setup_needed = null;
        server_note = "";
        say_github("Making a private place for it on GitHub…");
        try {
            var made = yield ((!) github).set_up_github_repository(target.project_id);
            if (current != generation) return;
            if (made.outcome != "ready") {
                working = false;
                setup_needed = made;
                say_github(GitHubSharingText.setup_needed(made));
                return;
            }
        } catch (Error e) {
            if (current != generation) return;
            working = false;
            say_github("Couldn't set it up on GitHub: %s".printf(e.message));
            return;
        }
        say_github("Sending your cards to GitHub…");
        var problem = yield SharedProjectSync.run((!) api, target.project_id, true, retry_ms);
        // Said even when they've moved to another project: this one is set up now.
        connected(target, problem == "", problem);
        if (current == generation) {
            working = false;
            say_github("");
        }
    }

    // Opens the page, then carries on once they've done what it asks.
    internal async void open_setup_page() {
        if (setup_needed == null || project == null || !((!) setup_needed).url.has_prefix("https://github.com/")) {
            return;
        }
        try {
            launcher.launch(((!) setup_needed).url);
        } catch (Error e) {
            say_github("Couldn't open the browser. Go to %s.".printf(((!) setup_needed).url));
        }
        if (waiting_for_setup) {
            return;
        }
        var current = generation;
        waiting_for_setup = true;
        for (var i = 0; i < SETUP_POLLS; i++) {
            yield wait(setup_poll_ms);
            if (current != generation || setup_needed == null) break;
            try {
                var now = yield ((!) github).set_up_github_repository(((!) project).project_id);
                if (current != generation || setup_needed == null) break;
                if (now.outcome == "ready") {
                    waiting_for_setup = false;
                    yield keep_on_github();
                    return;
                }
                if (now.url != ((!) setup_needed).url) {
                    setup_needed = now;
                    say_github(GitHubSharingText.setup_needed(now));
                }
            } catch (Error e) {
                continue; // a check that failed says nothing about what they did
            }
        }
        waiting_for_setup = false;
    }

    internal async void keep_on_server() {
        var address = address_entry.get_text().strip();
        if (working || project == null || api == null || address == "") {
            return;
        }
        if (KeepSafeText.is_web_address(address)) {
            say_server(KeepSafeText.WEB_ADDRESS);
            return;
        }
        var target = (!) project;
        var current = generation;
        working = true;
        github_note = "";
        setup_needed = null;
        stranger = null;
        say_server("Checking the server and sending your cards…");
        var problem = "";
        try {
            var result = yield controller.apply_project_git_remote_and_sync((!) api, target, address, "");
            if (!result.remote_saved) {
                if (current != generation) return;
                if (KeepSafeText.is_unknown_server(result)) {
                    yield introduce(address, result.trusted_elsewhere, current);
                    return;
                }
                working = false;
                say_server(KeepSafeText.not_connected(result));
                return;
            }
            problem = result.problem;
            connected(target, result.sync_outcome != null && ((!) result.sync_outcome).pull_succeeded, problem);
        } catch (GitRemoteSetupError.REMOTE_SAVED e) {
            connected(target, false, e.message);
        } catch (Error e) {
            if (current != generation) return;
            working = false;
            say_server("Couldn't set it up: %s".printf(e.message));
            return;
        }
        if (current == generation) {
            working = false;
            say_server("");
        }
    }

    // The server isn't one this device knows. Shows its key, to be checked and trusted.
    private async void introduce(string address, bool trusted_elsewhere, uint current) {
        string host = "", port = "";
        var note = KeepSafeText.CANT_IDENTIFY;
        ServerIdentity? found = null;
        if (home_directory != null && ServerIdentity.parse_address(address, out host, out port)) {
            if (yield KnownServers.knows(controller, (!) home_directory, host, port)) {
                note = KeepSafeText.server_changed(host, trusted_elsewhere);
            } else {
                found = yield KnownServers.ask(controller, host, port);
                if (found != null) note = KeepSafeText.new_server((!) found);
            }
        }
        if (current != generation) return;
        working = false;
        stranger = found;
        say_server(note);
    }

    internal async void trust_server() {
        if (stranger == null || home_directory == null || working) {
            return;
        }
        try {
            KnownServers.trust((!) home_directory, (!) stranger);
        } catch (Error e) {
            say_server("Couldn't remember the server: %s".printf(e.message));
            return;
        }
        yield keep_on_server();
    }

    internal async void make_key() {
        if (home_directory == null || public_key != "") {
            return;
        }
        var folder = Path.build_filename((!) home_directory, ".ssh");
        var path = Path.build_filename(folder, "id_ed25519");
        make_key_btn.set_sensitive(false);
        if (DirUtils.create_with_parents(folder, 0700) == 0 && !FileUtils.test(path, FileTest.EXISTS)) {
            yield controller.generate_ssh_key("Holder on %s".printf(Environment.get_host_name()), path);
        }
        make_key_btn.set_sensitive(true);
        read_key();
        server_note = public_key != "" ? "" : "Couldn't make a key in %s.".printf(folder);
        render();
    }

    private void read_key() {
        public_key = home_directory != null ? KeepSafeText.public_key_in((!) home_directory) : "";
    }

    private void copy_key() {
        toast_requested(clipboard.set_text(public_key) ? "Copied the key." : "Couldn't copy the key.");
    }

    private async void wait(uint ms) {
        Timeout.add(ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }

    private void say_github(string text) {
        github_note = text;
        render();
    }

    private void say_server(string text) {
        server_note = text;
        render();
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        heading = new Gtk.Label("Keep this project safe") { xalign = 0.0f };
        heading.add_css_class("title-4");
        root.append(heading);
        explanation = dim_label("");
        root.append(explanation);

        // Side by side, or one above the other when there's no room.
        var choices = new Gtk.FlowBox() {
            selection_mode = Gtk.SelectionMode.NONE, max_children_per_line = 2, min_children_per_line = 1,
            homogeneous = true, column_spacing = 12, row_spacing = 12
        };
        github_choice = build_github_choice();
        add_choice(choices, github_choice);
        add_choice(choices, build_server_choice());
        root.append(choices);
        return root;
    }

    private static void add_choice(Gtk.FlowBox choices, Gtk.Widget choice) {
        choices.append(new Gtk.FlowBoxChild() { child = choice, focusable = false });
    }

    private static Gtk.Box choice_box(string title) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8) {
            margin_top = 12, margin_bottom = 12, margin_start = 12, margin_end = 12, valign = Gtk.Align.START
        };
        var label = new Gtk.Label(title) { xalign = 0.0f };
        label.add_css_class("heading");
        box.append(label);
        return box;
    }

    private static Gtk.Widget framed(Gtk.Widget content) {
        var card = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        card.add_css_class("card");
        card.append(content);
        return card;
    }

    private static Gtk.Label dim_label(string text) {
        var label = new Gtk.Label(text) {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, width_chars = 25, max_width_chars = 45
        };
        label.add_css_class("dim-label");
        return label;
    }

    private Gtk.Widget build_github_choice() {
        var box = choice_box("GitHub");
        github_label = dim_label("");
        box.append(github_label);
        box.append(account_box.widget);
        github_btn = new Gtk.Button.with_label("Keep it on GitHub") { halign = Gtk.Align.START };
        github_btn.add_css_class("suggested-action");
        github_btn.clicked.connect(() => { keep_on_github.begin(); });
        box.append(github_btn);
        github_status = new Gtk.Label("") { xalign = 0.0f, wrap = true, max_width_chars = 50 };
        box.append(github_status);
        setup_btn = new Gtk.Button.with_label("Open GitHub") { halign = Gtk.Align.START };
        setup_btn.add_css_class("suggested-action");
        setup_btn.clicked.connect(() => { open_setup_page.begin(); });
        box.append(setup_btn);
        return framed(box);
    }

    private Gtk.Widget build_server_choice() {
        var box = choice_box("Another Git server");
        // First, so that it is seen without scrolling.
        server_status = new Gtk.Label("") { xalign = 0.0f, wrap = true, selectable = true, max_width_chars = 50 };
        box.append(server_status);
        trust_btn = new Gtk.Button.with_label("Trust this server") { halign = Gtk.Align.START };
        trust_btn.clicked.connect(() => { trust_server.begin(); });
        box.append(trust_btn);
        key_label = dim_label("");
        box.append(key_label);
        var key_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        key_text = new Gtk.Label("") {
            xalign = 0.0f, selectable = true, hexpand = true, ellipsize = Pango.EllipsizeMode.MIDDLE, max_width_chars = 14
        };
        key_text.add_css_class("monospace");
        key_row.append(key_text);
        copy_key_btn = new Gtk.Button.with_label("Copy the key");
        copy_key_btn.clicked.connect(() => { copy_key(); });
        key_row.append(copy_key_btn);
        make_key_btn = new Gtk.Button.with_label("Make a key") { halign = Gtk.Align.START };
        make_key_btn.clicked.connect(() => { make_key.begin(); });
        key_row.append(make_key_btn);
        box.append(key_row);

        box.append(dim_label("Then enter the repository's SSH address:"));
        var address_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        address_entry = new Gtk.Entry() { placeholder_text = "git@example.com:alice/notes.git", hexpand = true, width_chars = 14 };
        address_entry.update_property(Gtk.AccessibleProperty.LABEL, "The repository's SSH address", -1);
        address_entry.changed.connect(() => {
            // What was said is about the address before.
            if (stranger != null) {
                stranger = null;
                server_note = "";
                render();
            }
            render_buttons();
        });
        address_entry.activate.connect(() => { keep_on_server.begin(); });
        address_row.append(address_entry);
        server_btn = new Gtk.Button.with_label("Keep it there");
        server_btn.clicked.connect(() => { keep_on_server.begin(); });
        address_row.append(server_btn);
        box.append(address_row);
        return framed(box);
    }

    private void render_buttons() {
        var ready = !working && project != null && api != null;
        github_btn.set_sensitive(ready && setup_needed == null);
        server_btn.set_sensitive(ready && address_entry.get_text().strip() != "");
    }

    private void render() {
        var encrypted = project == null || ((!) project).privacy_mode == "encrypted_git";
        explanation.set_text(project == null ? "Select a project to keep it safe." : KeepSafeText.INTRO);
        github_choice.set_sensitive(github != null);
        github_label.set_text(KeepSafeText.github_choice(github != null, encrypted));
        account_box.widget.set_visible(github != null && !working);
        github_btn.set_visible(account_box.signed_in);
        github_status.set_text(github_note);
        github_status.set_visible(github_note != "");
        setup_btn.set_visible(setup_needed != null && !working);

        address_entry.set_sensitive(!working);
        key_label.set_text(public_key != ""
            ? "Make an empty, private repository there, and add this device's key to your account:"
            : "The server knows this device by an SSH key. It doesn't have one yet.");
        key_text.set_text(public_key);
        key_text.set_visible(public_key != "");
        copy_key_btn.set_visible(public_key != "");
        make_key_btn.set_visible(public_key == "" && home_directory != null);
        server_status.set_text(server_note);
        server_status.set_visible(server_note != "");
        trust_btn.set_visible(stranger != null && !working);
        render_buttons();
    }
}

}
