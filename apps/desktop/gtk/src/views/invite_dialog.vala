namespace HolderLinux {

// Invite Someone: signs in to GitHub if needed, asks who and for the file's password, shows what is
// being done, then hands over what to send them.
public class InviteDialog : Adw.Dialog {
    private ProjectInvite? invite;
    private GitHubAccountBox account;
    private IFilePicker file_picker;
    private ITextClipboard clipboard;
    private IUriLauncher launcher;
    private RecoveryService files = new RecoveryService();
    private Gtk.Stack pages = new Gtk.Stack() { vhomogeneous = false };
    private bool signed_in_here = false;

    private Gtk.Label code_label = text_label("");
    private Gtk.Label sign_in_note = text_label("");
    internal Gtk.Button code_btn { get; private set; }
    internal Gtk.Button retry_code_btn { get; private set; }
    internal Adw.EntryRow who_entry { get; private set; }
    internal Adw.PasswordEntryRow password_entry { get; private set; }
    private Gtk.Label ask_note = text_label("");
    internal Gtk.Button go_btn { get; private set; }
    private Adw.PreferencesGroup steps = new Adw.PreferencesGroup();
    private Gee.ArrayList<Adw.ActionRow> step_rows = new Gee.ArrayList<Adw.ActionRow>();
    private Gtk.Label allow_note = text_label("");
    internal Gtk.Button allow_btn { get; private set; }
    private Adw.ActionRow file_row;
    private Adw.ActionRow message_row;
    internal Gtk.Button save_btn { get; private set; }
    internal Gtk.Button copy_btn { get; private set; }
    private Gtk.Label message_label = text_label("");

    // Without an invitation, this only signs in.
    public InviteDialog(ProjectInvite? invite, GitHubAccountBox account, IFilePicker? file_picker = null,
                        ITextClipboard? clipboard = null, IUriLauncher? launcher = null) {
        // As tall as each step needs.
        Object(follows_content_size: true, width_request: 340);
        this.invite = invite;
        this.account = account;
        this.file_picker = file_picker ?? new GtkFilePicker();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        this.launcher = launcher ?? new AppInfoUriLauncher();
        pages.add_named(build_sign_in(), "sign-in");
        pages.add_named(build_ask(), "ask");
        pages.add_named(build_working(), "working");
        pages.add_named(build_allow(), "allow");
        pages.add_named(build_send(), "send");
        var view = new Adw.ToolbarView() {
            content = new Gtk.ScrolledWindow() {
                child = new Adw.Clamp() { child = pages, maximum_size = 460 },
                hscrollbar_policy = Gtk.PolicyType.NEVER, propagate_natural_height = true
            }
        };
        view.add_top_bar(new Adw.HeaderBar());
        child = view;
        account.changed.connect(render);
        account.account_changed.connect(signed_in);
        if (invite != null) {
            ((!) invite).watched = true;
            ((!) invite).changed.connect(render);
        }
        closed.connect(leave);
        render();
        if (needs_sign_in()) account.sign_in.begin();
    }

    public string shown_page() {
        return pages.visible_child_name;
    }

    private bool needs_sign_in() {
        return !account.signed_in && (invite == null || ((!) invite).invites);
    }

    private void signed_in() {
        if (!account.signed_in) return;
        signed_in_here = true;
        if (invite == null) close();
        else render();
    }

    private void leave() {
        if (!signed_in_here) account.cancel.begin();
        if (invite != null) ((!) invite).watched = false;
    }

    private Gtk.Widget build_sign_in() {
        code_label.add_css_class("title-1");
        code_label.xalign = 0.5f;
        code_label.selectable = true;
        code_btn = main_button("Copy Code and Open GitHub");
        code_btn.clicked.connect(() => {
            clipboard.set_text(account.user_code);
            account.open_verification_page();
        });
        retry_code_btn = main_button("Try Again");
        retry_code_btn.clicked.connect(() => { account.sign_in.begin(); });
        return page({
            text_label("GitHub will open in your browser. Sign in or make an account, then enter this code. Holder " +
                       "carries on by itself."),
            code_label, sign_in_note, code_btn, retry_code_btn
        });
    }

    private Gtk.Widget build_ask() {
        go_btn = main_button(invite != null && ((!) invite).invites ? "Invite" : "Make the File");
        go_btn.clicked.connect(go);
        var group = new Adw.PreferencesGroup();
        who_entry = new Adw.EntryRow() { title = "Their GitHub username" };
        who_entry.entry_activated.connect(go);
        group.add(who_entry);
        password_entry = new Adw.PasswordEntryRow() { title = "A password for the file" };
        password_entry.entry_activated.connect(go);
        group.add(password_entry);
        if (invite != null) {
            who_entry.visible = ((!) invite).invites;
            who_entry.text = ((!) invite).login;
            password_entry.visible = ((!) invite).encrypted;
        }
        who_entry.changed.connect(render_go);
        password_entry.changed.connect(render_go);
        var advice = text_label(RecoveryDialogPin.ADVICE);
        advice.add_css_class("dim-label");
        advice.visible = password_entry.visible;
        return page({ group, advice, ask_note, go_btn });
    }

    private Gtk.Widget build_working() {
        var note = text_label("You can close this. Holder carries on.");
        note.add_css_class("dim-label");
        return page({ steps, note });
    }

    private Gtk.Widget build_allow() {
        allow_btn = main_button("Open GitHub");
        allow_btn.clicked.connect(() => { ((!) invite).open_setup_page.begin(launcher); });
        return page({ allow_note, allow_btn });
    }

    private Gtk.Widget build_send() {
        var group = new Adw.PreferencesGroup();
        file_row = new Adw.ActionRow() {
            title = "1. The project file", subtitle = "They open this in Holder.", use_markup = false
        };
        save_btn = new Gtk.Button.with_label("Save…") { valign = Gtk.Align.CENTER };
        save_btn.add_css_class("suggested-action");
        save_btn.clicked.connect(() => { save_file.begin(); });
        file_row.add_suffix(save_btn);
        group.add(file_row);
        message_row = new Adw.ActionRow() {
            title = "2. A message to go with it", subtitle = "Says what to do with the file."
        };
        copy_btn = new Gtk.Button.with_label("Copy") { valign = Gtk.Align.CENTER };
        copy_btn.clicked.connect(copy_message);
        message_row.add_suffix(copy_btn);
        group.add(message_row);
        if (invite != null && ((!) invite).encrypted) {
            group.add(new Adw.ActionRow() {
                title = "3. The password",
                subtitle = "Send it another way, such as by text or in person. Never with the file."
            });
        }
        message_label.selectable = true;
        message_label.add_css_class("dim-label");
        var done_btn = new Gtk.Button.with_label("Done") { halign = Gtk.Align.CENTER };
        done_btn.add_css_class("pill");
        done_btn.clicked.connect(() => { close(); });
        return page({ group, message_label, done_btn });
    }

    private void go() {
        if (go_btn.sensitive) ((!) invite).start.begin(who_entry.text, password_entry.text);
    }

    private void render_go() {
        go_btn.sensitive = invite != null && (!who_entry.visible || who_entry.text.strip() != "") &&
            (!password_entry.visible || RecoveryDialogPin.is_submittable(password_entry.text));
    }

    private void render() {
        if (needs_sign_in()) {
            var code = account.user_code;
            code_label.label = code;
            code_label.visible = code != "";
            code_btn.visible = code != "" || !account.has_trouble;
            code_btn.sensitive = code != "";
            sign_in_note.label = account.trouble;
            sign_in_note.visible = account.has_trouble;
            retry_code_btn.visible = code == "" && account.has_trouble;
            show_page("sign-in", "Sign In to GitHub", code_btn);
            return;
        }
        if (invite == null) return;
        var it = (!) invite;
        switch (it.stage) {
        case InviteStage.ASK:
            ask_note.label = it.note;
            ask_note.visible = it.note != "";
            render_go();
            var title = "Invite Someone";
            if (!it.invites) title = it.login != "" ? "A File for %s".printf(it.login) : "The Project File";
            show_page("ask", title, who_entry.visible && who_entry.text == "" ? (Gtk.Widget) who_entry : password_entry);
            break;
        case InviteStage.WORKING:
            render_steps(it);
            show_page("working", it.invites ? "Inviting %s".printf(it.login) : "Making the File", null);
            break;
        case InviteStage.ALLOW:
            allow_note.label = it.note;
            show_page("allow", "Allow Holder on GitHub", allow_btn);
            break;
        case InviteStage.SEND:
            message_label.label = it.message();
            show_page("send", it.login != "" ? "Now Send It to %s".printf(it.login) : "Now Send It to Them", save_btn);
            break;
        }
    }

    // Focus moves only when the page does, not while someone types.
    private void show_page(string name, string page_title, Gtk.Widget? focus) {
        title = page_title;
        if (pages.visible_child_name == name && focus_widget != null) return;
        pages.visible_child_name = name;
        if (focus != null) focus_widget = focus;
    }

    private void render_steps(ProjectInvite it) {
        // A window opened later has none yet.
        if (it.step == 0 || step_rows.size == 0) {
            foreach (var row in step_rows) steps.remove(row);
            step_rows.clear();
            foreach (var name in it.steps) {
                var row = new Adw.ActionRow() { use_markup = false, title = name };
                var mark = new Gtk.Stack() { valign = Gtk.Align.CENTER };
                mark.add_named(new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0), "waiting");
                mark.add_named(new Gtk.Spinner() { spinning = true }, "busy");
                mark.add_named(new Gtk.Image.from_icon_name("object-select-symbolic"), "done");
                row.add_suffix(mark);
                row.set_data<unowned Gtk.Stack>("mark", mark);
                steps.add(row);
                step_rows.add(row);
            }
        }
        for (var i = 0; i < step_rows.size; i++) {
            var state = i < it.step ? "done" : i == it.step ? "busy" : "waiting";
            unowned Gtk.Stack mark = step_rows[i].get_data<unowned Gtk.Stack>("mark");
            mark.visible_child_name = state;
            step_rows[i].subtitle = i < it.step ? "Done" : "";
        }
    }

    internal async void save_file() {
        var window = get_root() as Gtk.Window;
        if (window == null || invite == null) return;
        var it = (!) invite;
        try {
            var chosen = yield file_picker.save_file((!) window, "Save Project File",
                                                     GitHubSharingText.share_filename(it.project.name));
            if (chosen == null) return;
            files.save_payload_to_path(((!) chosen).get_path() ?? "", it.file);
            file_row.subtitle = "Saved as %s. Attach it to your message.".printf(((!) chosen).get_basename() ?? "the file");
            save_btn.label = "Save Again…";
            save_btn.remove_css_class("suggested-action");
        } catch (Gtk.DialogError.DISMISSED e) {
            return;
        } catch (IOError.CANCELLED e) {
            return;
        } catch (Error e) {
            file_row.subtitle = "Couldn't save the file: %s".printf(e.message);
        }
    }

    private void copy_message() {
        message_row.subtitle = clipboard.set_text(((!) invite).message()) ? "Copied." : "Couldn't copy the message.";
    }

    private static Gtk.Widget page(Gtk.Widget[] parts) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24, width_request = 292
        };
        foreach (var part in parts) box.append(part);
        return box;
    }

    private static Gtk.Button main_button(string label) {
        var button = new Gtk.Button.with_label(label) { halign = Gtk.Align.CENTER };
        button.add_css_class("suggested-action");
        button.add_css_class("pill");
        return button;
    }

    private static Gtk.Label text_label(string text) {
        return new Gtk.Label(text) {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, max_width_chars = 52
        };
    }
}

}
