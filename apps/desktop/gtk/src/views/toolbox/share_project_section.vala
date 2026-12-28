namespace HolderLinux {

// Share project: invites someone by GitHub username, then makes the project's file to send them. A
// project that's only on this device gets a private repository first.
// Sending the file works for any Git host, and without a GitHub sign-in.
public class ShareProjectSection : Object {
    public const uint SETUP_POLL_MS = 3000;
    private const int SETUP_POLLS = 200;

    private IHolderApi? api;
    private IGitHubSharingApi? github;
    private IFilePicker file_picker;
    private ITextClipboard clipboard;
    private IRecoveryService files;
    private IUriLauncher launcher;
    private uint retry_ms;
    private uint setup_poll_ms;
    private Project? project;
    private GitHubProjectSharing? sharing;
    private string sharing_error = "";
    private bool checking = false;
    private bool working = false;
    private uint generation = 0;

    // What was last done: the access GitHub gave, kept even when the file then couldn't be made,
    // and the file, so that it can be saved again without inviting again or retyping the password.
    private string sent_login = "";
    private string sent_outcome = "";
    private int64 sent_invitation = 0;
    private string sent_file = "";
    private string note = "";
    private string step = ""; // what's being done while working
    // What has to be put right on GitHub first, and whether that's being waited for.
    private GitHubSetupResult? setup_needed;
    private bool waiting_for_setup = false;

    internal GitHubAccountBox account_box;
    private Gtk.Label explanation;
    private Gtk.Button retry_btn;
    private Gtk.Box form;
    private Gtk.Entry login_entry;
    private Gtk.PasswordEntry password_entry;
    private Gtk.Label password_note;
    private Gtk.Button send_btn;
    private Gtk.Label result_label;
    private Gtk.Button setup_btn;
    private Gtk.Box again_box;
    private Gtk.Button contributors_btn;

    public Gtk.Widget widget { get; private set; }

    public signal void contributors_requested();
    public signal void toast_requested(string message);

    public ShareProjectSection(IFilePicker? file_picker = null,
                               ITextClipboard? clipboard = null,
                               GitHubAccountBox? account_box = null,
                               IUriLauncher? launcher = null,
                               uint retry_ms = SharedProjectSync.RETRY_MS,
                               uint setup_poll_ms = SETUP_POLL_MS) {
        this.launcher = launcher ?? new AppInfoUriLauncher();
        this.retry_ms = retry_ms;
        this.setup_poll_ms = setup_poll_ms;
        this.file_picker = file_picker ?? new GtkFilePicker();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        this.files = new RecoveryService();
        this.account_box = account_box ?? new GitHubAccountBox();
        this.account_box.account_changed.connect(() => { refresh.begin(); });
        widget = build_ui();
        render();
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        github = api as IGitHubSharingApi;
        account_box.set_api_client(github);
        generation++;
        working = false;
        sharing = null;
        sharing_error = "";
        checking = false;
        forget_sent();
        render();
    }

    // Returns whether it is another project, or the same one shared another way.
    public bool set_project(Project? selected) {
        var same = project != null && selected != null &&
            ((!) project).project_id == ((!) selected).project_id &&
            remote_of(project) == remote_of(selected) &&
            ((!) project).privacy_mode == ((!) selected).privacy_mode &&
            ((!) project).can_be_shared == ((!) selected).can_be_shared;
        var unchanged = same || (project == null && selected == null);
        project = selected;
        if (unchanged) {
            return false;
        }
        generation++;
        working = false;
        sharing = null;
        sharing_error = "";
        checking = false;
        login_entry.set_text("");
        password_entry.set_text("");
        forget_sent();
        render();
        return true;
    }

    public async void refresh() {
        if (!can_be_shared() || github == null) {
            render();
            return;
        }
        var current = generation;
        checking = sharing == null;
        render();
        yield account_box.refresh();
        if (current != generation || project == null || github == null) return;
        if (remote_of(project) == "") {
            checking = false;
            render();
            return;
        }
        try {
            var read = yield ((!) github).get_github_sharing(((!) project).project_id);
            if (current != generation) return;
            sharing = read;
            sharing_error = "";
        } catch (Error e) {
            if (current != generation) return;
            sharing = null;
            sharing_error = e.message;
        }
        checking = false;
        render();
    }

    // Invites the person named when this account can, then makes and saves the project's file:
    // never the file for someone who couldn't be invited.
    internal async void send() {
        if (working || !can_be_shared() || api == null) {
            return;
        }
        var target = (!) project;
        var current = generation;
        var encrypted = is_encrypted(target);
        var password = encrypted ? RecoveryDialogPin.normalize(password_entry.get_text()) : "";
        var login = "";
        if (can_invite()) {
            var typed = GitHubSharingText.login_name(login_entry.get_text());
            if (typed == null) {
                note = "That isn't a GitHub username.";
                render();
                return;
            }
            login = (!) typed;
        }
        // A file still owed after an invitation needs only the file.
        var owed = login != "" && sent_file == "" && sent_outcome != "" && sent_login.down() == login.down();
        if (!owed) {
            forget_sent();
        }
        note = "";
        step = "";
        setup_needed = null;
        working = true;
        render();

        if (login != "" && !owed) {
            if (!(yield put_on_github(target, current))) return;
            say_step("Inviting %s…".printf(login));
            GitHubInvitationResult invitation;
            try {
                invitation = yield ((!) github).invite_github_contributor(target.project_id, login);
            } catch (Error e) {
                if (current != generation) return;
                working = false;
                note = "Couldn't invite %s: %s".printf(login, e.message);
                render();
                return;
            }
            var said = GitHubSharingText.invited(login, invitation.outcome);
            if (current != generation) {
                // GitHub has changed who can push, so it's said wherever they are now.
                if (said != "") toast_requested("%s: %s".printf(target.name, said));
                return;
            }
            if (said == "") {
                working = false;
                note = "GitHub has no account called %s.".printf(login);
                render();
                return;
            }
            sent_login = login;
            sent_outcome = invitation.outcome;
            sent_invitation = invitation.invitation_id;
            render();
        }

        say_step("Making the file…");
        string file;
        try {
            if (sent_invitation != 0) {
                file = yield ((!) github).write_github_share_file(target.project_id, password, sent_invitation);
            } else {
                var exported = yield ((!) api).export_project_recovery_token(
                    target.project_id, password, "share");
                file = exported.recovery_token;
            }
            if (file.strip() == "") {
                throw new IOError.FAILED("The file was empty.");
            }
        } catch (Error e) {
            if (current != generation) return;
            working = false;
            note = "Couldn't make the project's file, so there is nothing to send yet. Try again. (%s)".printf(e.message);
            render();
            return;
        }
        if (current != generation) return;
        working = false;
        sent_file = file;
        login_entry.set_text("");
        password_entry.set_text("");
        render();
        yield save_file();
    }

    // Makes sure the invited person will find the project's cards. Says why not when it can't.
    private async bool put_on_github(Project target, uint current) {
        try {
            if (remote_of(target) == "") {
                say_step("Making a private place for it on GitHub…");
                var made = yield ((!) github).set_up_github_repository(target.project_id);
                if (current != generation) return false;
                if (made.outcome != "ready") {
                    working = false;
                    setup_needed = made;
                    note = GitHubSharingText.setup_needed(made);
                    render();
                    return false;
                }
                foreach (var listed in yield ((!) api).list_projects()) {
                    if (listed.project_id == target.project_id) target.git_remote_url = listed.git_remote_url;
                }
                if (current != generation) return false;
                sharing = new GitHubProjectSharing(made.repository, "admin");
                sharing_error = "";
            }
        } catch (Error e) {
            if (current != generation) return false;
            working = false;
            note = "Couldn't set the project up on GitHub: %s".printf(e.message);
            render();
            return false;
        }
        say_step("Sending the cards to GitHub…");
        var problem = yield SharedProjectSync.run((!) api, target.project_id, true, retry_ms);
        if (current != generation) return false;
        if (problem != "") {
            working = false;
            note = "Couldn't send the project's cards to GitHub, so nobody has been invited yet. Try again. (%s)"
                .printf(problem);
            render();
            return false;
        }
        return true;
    }

    // Opens the page, then carries on once they've done what it asks.
    internal async void open_setup_page() {
        if (setup_needed == null || project == null || !((!) setup_needed).url.has_prefix("https://github.com/")) {
            return;
        }
        try {
            launcher.launch(((!) setup_needed).url);
        } catch (Error e) {
            note = "Couldn't open the browser. Go to %s.".printf(((!) setup_needed).url);
            render();
        }
        if (waiting_for_setup) {
            return;
        }
        var current = generation;
        var project_id = ((!) project).project_id;
        var login = login_entry.get_text();
        var password = password_entry.get_text();
        waiting_for_setup = true;
        for (var i = 0; i < SETUP_POLLS; i++) {
            yield wait(setup_poll_ms);
            // Done by hand meanwhile, or no longer what they want.
            if (current != generation || setup_needed == null || login_entry.get_text() != login ||
                password_entry.get_text() != password) {
                break;
            }
            try {
                var now = yield ((!) github).set_up_github_repository(project_id);
                if (current != generation || setup_needed == null) break;
                if (now.outcome == "ready") {
                    waiting_for_setup = false;
                    yield send();
                    return;
                }
                if (now.url != ((!) setup_needed).url) {
                    setup_needed = now;
                    note = GitHubSharingText.setup_needed(now);
                    render();
                }
            } catch (Error e) {
                continue; // a check that failed says nothing about what they did
            }
        }
        waiting_for_setup = false;
    }

    private async void wait(uint ms) {
        Timeout.add(ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }

    private void say_step(string text) {
        step = text;
        render();
    }

    internal async void save_file() {
        var window = widget.get_root() as Gtk.Window;
        if (sent_file == "" || project == null || window == null) {
            return;
        }
        var current = generation;
        // Taken first: they can pick another project while the file chooser is open.
        var file = sent_file;
        var saved = "";
        var problem = "";
        try {
            var chosen = yield file_picker.save_file((!) window, "Save project file",
                                                     GitHubSharingText.share_filename(((!) project).name));
            if (chosen == null) return;
            files.save_payload_to_path(((!) chosen).get_path() ?? "", file);
            saved = ((!) chosen).get_basename() ?? "the file";
        } catch (Gtk.DialogError.DISMISSED e) {
            problem = "The file wasn't saved. Save it when you're ready to send it.";
        } catch (IOError.CANCELLED e) {
            problem = "The file wasn't saved. Save it when you're ready to send it.";
        } catch (Error e) {
            problem = "Couldn't save the file: %s".printf(e.message);
        }
        if (saved != "") {
            toast_requested("Saved %s. Send it to them.".printf(saved));
        }
        if (current != generation) return;
        note = problem;
        render();
    }

    private void copy_message() {
        if (project == null) {
            return;
        }
        var repository = sharing != null && sent_invitation == 0 && GitHubSharingText.has_to_accept(sent_outcome)
            ? ((!) sharing).repository : "";
        var copied = clipboard.set_text(GitHubSharingText.share_message(
            ((!) project).name, repository, is_encrypted((!) project)));
        toast_requested(copied ? "Copied the message." : "Couldn't copy the message.");
    }

    private void forget_sent() {
        sent_login = "";
        sent_outcome = "";
        sent_invitation = 0;
        sent_file = "";
        setup_needed = null;
        note = "";
    }

    private bool can_invite() {
        if (project != null && remote_of(project) == "") {
            return github != null && account_box.signed_in;
        }
        return sharing != null && ((!) sharing).can_manage;
    }

    private static string remote_of(Project? project) {
        return project != null ? (((!) project).git_remote_url ?? "").strip() : "";
    }

    private static bool is_encrypted(Project project) {
        return project.privacy_mode == "encrypted_git";
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        // Beside the heading, so it's in sight without scrolling and whatever the project.
        var top = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 12);
        var heading = new Gtk.Label("Share project") { xalign = 0.0f, hexpand = true };
        heading.add_css_class("heading");
        top.append(heading);
        var open_shared = new Gtk.Button.with_label("Open Shared Project…");
        open_shared.set_tooltip_text("Open a project file that someone sent you");
        open_shared.set_action_name("win.open-shared-project");
        top.append(open_shared);
        root.append(top);
        root.append(account_box.widget);

        explanation = new Gtk.Label("") { xalign = 0.0f, wrap = true };
        explanation.add_css_class("dim-label");
        root.append(explanation);
        retry_btn = new Gtk.Button.with_label("Try again") { halign = Gtk.Align.START };
        retry_btn.clicked.connect(() => { refresh.begin(); });
        root.append(retry_btn);

        form = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) { halign = Gtk.Align.START };
        login_entry = new Gtk.Entry() { placeholder_text = "GitHub username", width_chars = 32 };
        login_entry.update_property(Gtk.AccessibleProperty.LABEL, "GitHub username", -1);
        login_entry.changed.connect(() => { render_send_button(); });
        login_entry.activate.connect(() => { send_if_ready(); });
        form.append(login_entry);
        password_entry = new Gtk.PasswordEntry() { placeholder_text = "Password for the file", show_peek_icon = true };
        password_entry.update_property(Gtk.AccessibleProperty.LABEL, "Password for the file", -1);
        password_entry.changed.connect(() => { render_send_button(); });
        password_entry.activate.connect(() => { send_if_ready(); });
        form.append(password_entry);
        password_note = new Gtk.Label("A few unrelated words are harder to guess than a short number.") {
            xalign = 0.0f, wrap = true
        };
        password_note.add_css_class("caption");
        password_note.add_css_class("dim-label");
        form.append(password_note);
        send_btn = new Gtk.Button() { halign = Gtk.Align.START };
        send_btn.add_css_class("suggested-action");
        send_btn.clicked.connect(() => { send.begin(); });
        form.append(send_btn);
        root.append(form);

        result_label = new Gtk.Label("") { xalign = 0.0f, wrap = true, selectable = true };
        root.append(result_label);
        setup_btn = new Gtk.Button.with_label("Open GitHub") { halign = Gtk.Align.START };
        setup_btn.add_css_class("suggested-action");
        setup_btn.clicked.connect(() => { open_setup_page.begin(); });
        root.append(setup_btn);
        again_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var save_btn = new Gtk.Button.with_label("Save the file again");
        save_btn.clicked.connect(() => { save_file.begin(); });
        again_box.append(save_btn);
        var copy_btn = new Gtk.Button.with_label("Copy message to send with it");
        copy_btn.clicked.connect(() => { copy_message(); });
        again_box.append(copy_btn);
        root.append(again_box);

        contributors_btn = new Gtk.Button.with_label("See contributors") { halign = Gtk.Align.START };
        contributors_btn.clicked.connect(() => { contributors_requested(); });
        root.append(contributors_btn);
        return root;
    }

    private void send_if_ready() {
        if (send_btn.get_sensitive() && form.get_visible()) {
            send.begin();
        }
    }

    private void render_send_button() {
        var needs_password = project != null && is_encrypted((!) project);
        var ready = !needs_password || RecoveryDialogPin.is_submittable(password_entry.get_text());
        send_btn.set_sensitive(!working && api != null && ready &&
                               (!can_invite() || login_entry.get_text().strip() != ""));
    }

    // Home is private to one person.
    private bool can_be_shared() {
        return project != null && ((!) project).can_be_shared;
    }

    private void render() {
        var has_remote = remote_of(project) != "";
        var on_github = sharing == null || ((!) sharing).repository != "";
        account_box.widget.set_visible(can_be_shared() && github != null && !checking && on_github);
        if (project == null) {
            explanation.set_text("Select a project to share it.");
        } else if (!can_be_shared()) {
            explanation.set_text(GitHubSharingText.HOME_IS_PRIVATE);
        } else if (!has_remote) {
            // Not one expression: Vala 0.56.16 frees a string made inside nested conditions too early.
            var first_time = GitHubSharingText.share_first_time(account_box.signed_in, is_encrypted((!) project));
            if (github == null) first_time = GitHubSharingText.NO_REMOTE;
            else if (checking) first_time = "One moment…";
            explanation.set_text(first_time);
        } else if (checking) {
            explanation.set_text("Checking what you can do with this repository…");
        } else if (sharing_error != "") {
            explanation.set_text(("Couldn't check whether you can invite someone: %s\n" +
                "You can still send this project to someone who can already push to it.").printf(sharing_error));
        } else {
            explanation.set_text(GitHubSharingText.share_explanation(sharing ?? new GitHubProjectSharing()));
        }
        retry_btn.set_visible(sharing_error != "" ||
                              (sharing != null && ((!) sharing).access == "unknown"));

        // Nothing is offered while it's checked, so the form doesn't change under someone typing.
        form.set_visible(can_be_shared() && (has_remote || can_invite()) && !checking);
        login_entry.set_visible(can_invite());
        login_entry.set_sensitive(!working);
        var encrypted = project != null && is_encrypted((!) project);
        password_entry.set_visible(encrypted);
        password_entry.set_sensitive(!working);
        password_note.set_visible(encrypted);
        send_btn.set_label(working ? "Working…" : can_invite() ? "Share" : "Save project file");
        render_send_button();

        var said = new Gee.ArrayList<string>();
        var summary = GitHubSharingText.invited(sent_login, sent_outcome);
        if (summary != "") said.add(summary);
        if (sent_file != "" && encrypted) {
            said.add("Send the password some other way, such as by text or in person: never with the file.");
        }
        if (working && step != "") said.add(step);
        if (note != "") said.add(note);
        result_label.set_text(string.joinv("\n", said.to_array()));
        result_label.set_visible(said.size > 0);
        setup_btn.set_visible(setup_needed != null && !working);
        again_box.set_visible(sent_file != "");
        contributors_btn.set_visible(can_be_shared() && can_invite() && has_remote);
    }
}

}
