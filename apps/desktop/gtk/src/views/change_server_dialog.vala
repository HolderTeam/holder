namespace HolderLinux {

// Connects one project to a repository that somebody made, instead of the one it has.
public class ChangeServerDialog : Adw.Dialog {
    private IHolderApi api;
    private Project project;
    private GitSyncController controller;
    private ServerAccess access;
    private bool working = false;
    private ServerKeyRow key_row;
    private Gtk.ScrolledWindow scroll;
    internal Adw.EntryRow address_entry { get; private set; }
    internal Gtk.Label note { get; private set; }
    internal Gtk.Button trust_btn { get; private set; }
    internal Gtk.Button connect_btn { get; private set; }

    // problem says why the first sync there didn't finish; empty when it did.
    public signal void connected(bool pulled, string problem);

    public ChangeServerDialog(IHolderApi api, Project project, GitSyncController controller, ServerAccess access,
                              IUriLauncher launcher, ITextClipboard clipboard) {
        var has_one = !project.is_only_here;
        Object(title: has_one ? "Use Another Server" : "Use a Repository You Have", content_width: 480);
        this.api = api;
        this.project = project;
        this.controller = controller;
        this.access = access;
        access.forget_stranger();

        var let_in = new Adw.PreferencesGroup() {
            title = "1. Let This Computer In",
            description = "Add this public key to your account on the server. You only do it once. A repository on GitHub " +
                "doesn't need it if you've signed in to GitHub."
        };
        key_row = new ServerKeyRow(access, launcher, clipboard, false);
        key_row.said.connect(say);
        let_in.add(key_row);

        var where = new Adw.PreferencesGroup() {
            title = "2. Say Where It Goes",
            description = "The SSH address of an empty, private repository, or of one that already has this project."
        };
        address_entry = new Adw.EntryRow() { title = "Address, like git@example.com:alice/notes.git" };
        address_entry.changed.connect(address_typed);
        address_entry.entry_activated.connect(() => { connect_project.begin(); });
        where.add(address_entry);

        note = new Gtk.Label("") { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true };
        trust_btn = new Gtk.Button.with_label("Trust This Server") { halign = Gtk.Align.START };
        trust_btn.clicked.connect(trust_server);
        connect_btn = new Gtk.Button.with_label(has_one ? "Change Server" : "Connect") { halign = Gtk.Align.CENTER };
        connect_btn.add_css_class("suggested-action");
        connect_btn.add_css_class("pill");
        connect_btn.clicked.connect(() => { connect_project.begin(); });

        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24
        };
        box.append(let_in);
        box.append(where);
        box.append(note);
        box.append(trust_btn);
        if (has_one) {
            var old = new Gtk.Label("The copy on %s stays there, but isn't kept up to date any more.".printf(
                SyncText.server((project.git_remote_url ?? "").strip()))) { wrap = true, xalign = 0.0f };
            old.add_css_class("dim-label");
            box.append(old);
        }
        box.append(connect_btn);
        scroll = new Gtk.ScrolledWindow() {
            child = box, hscrollbar_policy = Gtk.PolicyType.NEVER, propagate_natural_height = true
        };
        var view = new Adw.ToolbarView() { content = scroll };
        view.add_top_bar(new Adw.HeaderBar());
        child = view;
        render();
    }

    private void render() {
        // Closing it wouldn't stop what it's doing.
        can_close = !working;
        key_row.render();
        note.visible = note.label != "";
        var asked = trust_btn.visible;
        trust_btn.visible = access.stranger != null && !working;
        if (trust_btn.visible && !asked) show_question();
        address_entry.sensitive = !working;
        connect_btn.sensitive = !working && access.stranger == null && address_entry.text.strip() != "";
    }

    // In a low window the question appears below the edge. Not by focusing it: Enter shouldn't trust a server.
    private void show_question() {
        int frames = 0;
        scroll.add_tick_callback((widget, clock) => {
            // It has its place after the first frame.
            if (++frames < 2) return Source.CONTINUE;
            Graphene.Rect bounds;
            if (trust_btn.compute_bounds((!) scroll.child, out bounds)) {
                var bottom = bounds.origin.y + bounds.size.height + 12;
                var shown = scroll.vadjustment;
                if (bottom > shown.value + shown.page_size) shown.value = bottom - shown.page_size;
            }
            return Source.REMOVE;
        });
    }

    private void say(string text) {
        note.label = text;
        render();
    }

    private void address_typed() {
        // What was said is about the address before.
        access.forget_stranger();
        say("");
    }

    private void trust_server() {
        try {
            access.trust();
        } catch (Error e) {
            say("Couldn't remember the server: %s".printf(e.message));
            return;
        }
        render();
        connect_project.begin();
    }

    internal async void connect_project() {
        if (!connect_btn.sensitive) return;
        var address = KeepSafeText.ssh_address(address_entry.text);
        if (KeepSafeText.is_web_address(address)) {
            say(KeepSafeText.WEB_ADDRESS);
            return;
        }
        working = true;
        say("Checking the server and sending your cards…");
        var problem = "";
        var pulled = false;
        try {
            var saved = yield GitSyncService.read_setup_project(api, project.project_id);
            if (address == (saved.git_remote_url ?? "").strip()) {
                stop_working("That's the address it has now.");
                return;
            }
            var refused = yield access.check_repository(api, project.project_id, address);
            if (refused != "") {
                stop_working(refused);
                return;
            }
            var result = yield controller.apply_project_git_remote_and_sync(api, saved, address, "");
            if (!result.remote_saved) {
                stop_working(KeepSafeText.not_connected(result.test_status, result.problem));
                return;
            }
            problem = result.problem;
            pulled = result.sync_outcome != null && ((!) result.sync_outcome).pull_succeeded;
        } catch (GitRemoteSetupError.REMOTE_SAVED e) {
            problem = e.message;
        } catch (Error e) {
            stop_working("Couldn't change it. %s".printf(e.message));
            return;
        }
        working = false;
        connected(pulled, problem);
        force_close();
    }

    private void stop_working(string text) {
        working = false;
        say(text);
    }
}

}
