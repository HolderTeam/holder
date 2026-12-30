namespace HolderLinux {

// For a project whose server doesn't let this computer in yet, as after opening a recovery file on a new one.
public class LetInDialog : Adw.Dialog {
    private IHolderApi api;
    private ServerAccess access;
    private Project project;
    private string address;
    private bool on_gitlab;
    private bool checking = false;
    private ServerKeyRow key_row;
    private Gtk.Label note = new Gtk.Label("") {
        xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
    };
    internal Gtk.Button key_btn { get { return key_row.button; } }
    internal Gtk.Button trust_btn { get; private set; }
    internal Gtk.Button continue_btn { get; private set; }

    // The server lets this computer in now.
    public signal void let_in();

    // problem is what access said when it last asked the server.
    public LetInDialog(IHolderApi api, ServerAccess access, Project project, string problem,
                       IUriLauncher launcher, ITextClipboard clipboard) {
        Object(title: "Let This Computer In", content_width: 480);
        this.api = api;
        this.access = access;
        this.project = project;
        address = project.git_remote_url ?? "";
        on_gitlab = ServerAccess.is_gitlab(address);
        string host, port;
        if (!ServerIdentity.parse_address(address, out host, out port)) host = "a server";

        var explanation = new Gtk.Label(("The cards of “%s” are on %s, which doesn't let this computer in yet. Add this " +
                                         "computer's public key to your account there. You only do it once.")
                                            .printf(project.name, on_gitlab ? "GitLab" : host)) {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
        };
        key_row = new ServerKeyRow(access, launcher, clipboard, on_gitlab);
        key_row.said.connect(say);
        var group = new Adw.PreferencesGroup();
        group.add(key_row);
        trust_btn = new Gtk.Button.with_label("Trust This Server") { halign = Gtk.Align.START };
        trust_btn.clicked.connect(trust_server);
        continue_btn = new Gtk.Button.with_label("Continue");
        continue_btn.add_css_class("suggested-action");
        continue_btn.add_css_class("pill");
        continue_btn.clicked.connect(() => { check.begin(); });

        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24
        };
        box.append(explanation);
        box.append(group);
        box.append(note);
        box.append(trust_btn);
        box.append(continue_btn);
        var view = new Adw.ToolbarView() { content = box };
        view.add_top_bar(new Adw.HeaderBar());
        child = view;
        say(problem);
    }

    private void say(string text) {
        note.label = text;
        note.visible = text != "";
        trust_btn.visible = access.stranger != null && !checking;
        // Trusting the server is what comes next, when that's being asked.
        continue_btn.sensitive = !checking && access.stranger == null;
    }

    private void trust_server() {
        try {
            access.trust();
            check.begin();
        } catch (Error e) {
            say("Couldn't remember the server: %s".printf(e.message));
        }
    }

    private async void check() {
        if (checking) return;
        checking = true;
        say("Checking that the server lets this computer in…");
        string problem;
        try {
            problem = yield access.check_repository(api, project.project_id, address);
        } catch (Error e) {
            problem = "Couldn't check. %s".printf(e.message);
        }
        checking = false;
        say(problem);
        if (problem == "" && get_mapped()) let_in();
    }
}

}
