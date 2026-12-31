namespace HolderLinux {

// Project Settings → Sharing: who can work on a project, inviting them, and what to send them.
public class SharingSettings : Object {
    // Someone in the list, whichever way GitHub knows them.
    private class Person : Object {
        public string login { get; construct; }
        public GitHubContributor? member;
        public GitHubInvitation? invitation;

        public Person(string login) {
            Object(login: login);
        }
    }

    private delegate void Confirmed();

    private IHolderApi api;
    private IGitHubSharingApi? github;
    private Project project;
    private IFilePicker? file_picker;
    private ITextClipboard? clipboard;
    private IUriLauncher? launcher;
    private uint retry_ms;
    private uint setup_poll_ms;
    private GitHubProjectSharing? sharing;
    private GitHubContributorList? people;
    private string problem = "";
    private bool loading = false;
    private bool working = false;
    private uint generation = 0;
    private Gee.HashMap<string, Person> listed = new Gee.HashMap<string, Person>();
    private Gee.ArrayList<Adw.PreferencesGroup> groups = new Gee.ArrayList<Adw.PreferencesGroup>();
    private SimpleActionGroup actions = new SimpleActionGroup();
    private ProjectInvite? invite;

    internal GitHubAccountBox account;
    internal Adw.AlertDialog? confirming;
    internal InviteDialog? inviting;
    public Adw.PreferencesPage page { get; private set; }

    // Something carries on after the page is closed, so this has to be kept and shown again.
    internal bool busy {
        get {
            return working || still_inviting;
        }
    }
    private bool still_inviting {
        get {
            return invite != null &&
                (((!) invite).stage == InviteStage.WORKING || ((!) invite).stage == InviteStage.ALLOW);
        }
    }

    public signal void recovery_file_requested();
    public signal void new_project_requested();
    public signal void said(string message);

    public SharingSettings(IHolderApi api, Project project, GitHubAccountBox? account = null,
                           IFilePicker? file_picker = null, ITextClipboard? clipboard = null,
                           IUriLauncher? launcher = null, uint retry_ms = SharedProjectSync.RETRY_MS,
                           uint setup_poll_ms = ProjectInvite.SETUP_POLL_MS) {
        this.api = api;
        this.github = api as IGitHubSharingApi;
        this.project = project;
        this.file_picker = file_picker;
        this.clipboard = clipboard;
        this.launcher = launcher;
        this.retry_ms = retry_ms;
        this.setup_poll_ms = setup_poll_ms;
        this.account = account ?? new GitHubAccountBox(launcher);
        this.account.set_api_client(github);
        this.account.account_changed.connect(() => { refresh.begin(); });
        page = new Adw.PreferencesPage() {
            name = "sharing", title = "Sharing", icon_name = "system-users-symbolic"
        };
        add_person_action("send-file");
        add_person_action("invite-again");
        add_person_action("remove");
        add_person_action("cancel-invitation");
        page.insert_action_group("sharing", actions);
        render();
    }

    // What the sidebar says under the page's name.
    public static string summary(Project project) {
        return project.can_be_shared ? "People and invitations" : "Only you";
    }

    public async void refresh() {
        var current = ++generation;
        if (!project.can_be_shared || github == null) {
            render();
            return;
        }
        loading = true;
        render();
        yield account.refresh();
        if (current != generation) return;
        var trouble = "";
        GitHubProjectSharing? read = null;
        GitHubContributorList? list = null;
        if (!project.is_only_here) {
            try {
                read = yield ((!) github).get_github_sharing(project.project_id);
                if (((!) read).can_manage) list = yield ((!) github).list_github_contributors(project.project_id);
            } catch (Error e) {
                trouble = e.message;
            }
            if (current != generation) return;
        }
        sharing = read;
        people = list;
        problem = trouble;
        loading = false;
        render();
    }

    // What is shown

    private void render() {
        foreach (var group in groups) page.remove(group);
        groups.clear();
        if (!project.can_be_shared) {
            render_home();
        } else if (github == null) {
            empty("Not Available", "Holder can't ask GitHub right now. Try again in a moment.");
        } else if (project.is_only_here) {
            render_only_here();
        } else if (sharing == null && loading) {
            add_group(new Adw.PreferencesGroup() { description = "Checking…" });
        } else if (problem != "") {
            trouble("Couldn't check who this project is shared with. %s".printf(problem));
        } else if (sharing != null) {
            render_shared((!) sharing);
        }
    }

    private void render_shared(GitHubProjectSharing it) {
        if (it.repository == "") {
            render_other_host();
            return;
        }
        switch (it.access) {
        case "admin":
            render_people();
            break;
        case "":
        case "signed_out":
            var sign_in = suggested("Sign In to GitHub…");
            sign_in.clicked.connect(() => { show_invite(null); });
            empty("Sign In to See Who's Here",
                  "Sign in to GitHub to see who can work on this project, and to invite people.", sign_in);
            break;
        case "read":
        case "write":
        case "maintain":
        case "triage":
            render_someone_elses(it);
            break;
        case "not_visible":
            var other = suggested("Use Another Account…");
            other.clicked.connect(() => { use_another_account.begin(); });
            empty("This Account Can't Open It", ("You're signed in to GitHub as %s, which can't see %s. Sign in as " +
                "the account it belongs to, or was shared with.").printf(account.login, it.repository), other);
            break;
        default:
            trouble("Couldn't check what this account can do with %s.".printf(it.repository));
            break;
        }
    }

    private void render_home() {
        var make = new Gtk.Button.with_label("New Project…") { halign = Gtk.Align.CENTER };
        make.add_css_class("pill");
        make.clicked.connect(() => { new_project_requested(); });
        empty("Only You", "Home is private to you, so it can't be shared. To share cards, make a project for them.", make, "user-home-symbolic");
        // Another device's Home, not chosen here, has nothing to offer on this one.
        if (!project.is_home) return;
        var devices = add_group(new Adw.PreferencesGroup() { title = "Your Own Devices" });
        var row = new Adw.ActionRow() {
            title = "Use it on another device",
            subtitle = "Open its recovery file there. Anyone with the file and its password can open all your " +
                       "projects, so keep it to yourself."
        };
        var save = new Gtk.Button.with_label("Save…") { valign = Gtk.Align.CENTER };
        save.clicked.connect(() => { recovery_file_requested(); });
        row.add_suffix(save);
        devices.add(row);
    }

    private void render_only_here() {
        var place = account.signed_in ? "your GitHub account" : "GitHub";
        var privacy = "GitHub can see the project's name, but not what's in it.";
        if (project.privacy_mode != "encrypted_git") privacy = "This project isn't encrypted, so GitHub can read it.";
        var button = suggested("Invite Someone…");
        button.clicked.connect(invite_someone);
        empty("Only You so Far", ("Invite someone, and Holder puts a private copy of this project on %s. Only the " +
            "people you invite can open it.\n\n%s").printf(place, privacy), button);
    }

    private void render_other_host() {
        var on_gitlab = (project.git_remote_url ?? "").contains("gitlab.com");
        var group = add_group(new Adw.PreferencesGroup() {
            title = "To Share It",
            description = on_gitlab ? "GitLab decides who can open this project."
                                    : "Its Git server decides who can open this project."
        });
        group.add(new Adw.ActionRow() {
            title = on_gitlab ? "1. Add the person on GitLab" : "1. Let the person in on the server",
            subtitle = "Give them access to this project's repository there."
        });
        var send = new Adw.ActionRow() {
            title = "2. Send them the project file", subtitle = "They open it in Holder, and the cards arrive."
        };
        var save = new Gtk.Button.with_label("Save File…") { valign = Gtk.Align.CENTER };
        save.clicked.connect(() => { show_invite(new ProjectInvite.only_file(api, project)); });
        send.add_suffix(save);
        group.add(send);
    }

    private void render_someone_elses(GitHubProjectSharing it) {
        var owner = it.repository.split("/")[0];
        var group = add_group(new Adw.PreferencesGroup() { title = "People" });
        group.add(person_row(owner, "Owner"));
        group.add(person_row("You", it.access == "write" || it.access == "maintain"
            ? "Can read and change everything here" : "Can read everything here"));
        add_note("Only %s can invite or remove people.".printf(owner));
    }

    private void render_people() {
        var group = add_group(new Adw.PreferencesGroup() { title = "People" });
        var add = suggested("Invite Someone…");
        add.remove_css_class("pill");
        add.sensitive = !working;
        add.clicked.connect(invite_someone);
        group.header_suffix = add;
        listed.clear();
        var list = people ?? new GitHubContributorList();
        foreach (var member in list.members) {
            var is_you = member.login.down() == account.login.down();
            var name = is_you ? "You" : member.login;
            if (member.owner || is_you) {
                group.add(person_row(name, member.owner ? "Owner" : "Can read and change everything here"));
                continue;
            }
            var person = new Person(member.login) { member = member };
            group.add(menu_row(person, "Can read and change everything here",
                               { "Send the File Again…", "send-file", "Remove…", "remove" }));
        }
        foreach (var invitation in list.invitations) {
            var person = new Person(invitation.login) { invitation = invitation };
            if (invitation.expired) {
                group.add(menu_row(person, "The invitation has run out",
                                   { "Invite Again…", "invite-again", "Cancel Invitation…", "cancel-invitation" }));
            } else {
                group.add(menu_row(person, "Invited, hasn't joined yet",
                                   { "Send the File Again…", "send-file", "Cancel Invitation…", "cancel-invitation" }));
            }
        }
        foreach (var left in list.leftover) {
            var person = new Person(left.login != "" ? left.login : "Someone") {
                member = new GitHubContributor(left.account_id, left.login != "" ? left.login : "Someone")
            };
            var text = GitHubSharingText.still_syncing(left);
            group.add(menu_row(person, text, { "Remove Their Devices…", "remove" }));
        }
        add_note("Everyone here can read, change and delete cards. Only you can invite or remove people.");
    }

    // Other people's names are shown as text, never read as markup.
    private static Adw.ActionRow person_row(string name, string subtitle) {
        var row = new Adw.ActionRow() { use_markup = false, title = name, subtitle = subtitle };
        row.add_prefix(new Adw.Avatar(32, name, true));
        return row;
    }

    private Adw.ActionRow menu_row(Person person, string subtitle, string[] entries) {
        var key = "%d".printf(listed.size);
        listed.set(key, person);
        var menu = new GLib.Menu();
        for (var i = 0; i < entries.length; i += 2) {
            var entry = new GLib.MenuItem(entries[i], null);
            entry.set_action_and_target_value("sharing." + entries[i + 1], new Variant.string(key));
            menu.append_item(entry);
        }
        var button = new Gtk.MenuButton() {
            icon_name = "view-more-symbolic", menu_model = menu, valign = Gtk.Align.CENTER, sensitive = !working
        };
        button.add_css_class("flat");
        button.update_property(Gtk.AccessibleProperty.LABEL, "More for %s".printf(person.login), -1);
        var row = person_row(person.login, subtitle);
        row.add_suffix(button);
        return row;
    }

    private Adw.PreferencesGroup add_group(Adw.PreferencesGroup group) {
        groups.add(group);
        page.add(group);
        return group;
    }

    private void add_note(string text) {
        var label = new Gtk.Label(text) { xalign = 0.0f, wrap = true };
        label.add_css_class("dim-label");
        var group = new Adw.PreferencesGroup();
        group.add(label);
        add_group(group);
    }

    private void empty(string title, string text, Gtk.Widget? button = null,
                       string icon = "system-users-symbolic") {
        var status = new Adw.StatusPage() {
            icon_name = icon, title = title, description = Markup.escape_text(text), child = button
        };
        status.add_css_class("compact");
        var group = new Adw.PreferencesGroup();
        group.add(status);
        add_group(group);
    }

    private void trouble(string text) {
        var again = suggested("Try Again");
        again.sensitive = !loading;
        again.clicked.connect(() => { refresh.begin(); });
        empty("Couldn't Check", text, again);
    }

    private static Gtk.Button suggested(string label) {
        var button = new Gtk.Button.with_label(label) { halign = Gtk.Align.CENTER, valign = Gtk.Align.CENTER };
        button.add_css_class("suggested-action");
        button.add_css_class("pill");
        return button;
    }

    // Inviting

    internal void invite_someone() {
        // One that carries on after its window was closed is shown again.
        if (still_inviting) {
            show_invite(invite);
            return;
        }
        start_invite();
    }

    private void start_invite(string login = "") {
        var repository = sharing != null ? ((!) sharing).repository : "";
        var made = new ProjectInvite(api, project, repository, retry_ms, setup_poll_ms);
        made.suggest(login);
        made.invited.connect(() => { refresh.begin(); });
        made.ended.connect((message) => { said(message); });
        invite = made;
        show_invite(made);
    }

    private void show_invite(ProjectInvite? shown) {
        var dialog = new InviteDialog(shown, account, file_picker, clipboard, launcher);
        inviting = dialog;
        dialog.present(page);
    }

    private void send_file_again(Person person) {
        var invitation = person.invitation != null ? ((!) person.invitation).invitation_id : 0;
        show_invite(new ProjectInvite.only_file(api, project, person.login, invitation));
    }

    private async void use_another_account() {
        yield account.sign_out();
        if (!account.signed_in) show_invite(null);
    }

    // Removing

    private void add_person_action(string name) {
        var action = new SimpleAction(name, VariantType.STRING);
        action.activate.connect(act_on_person);
        actions.add_action(action);
    }

    private void act_on_person(SimpleAction action, Variant? key) {
        var found = listed.get(((!) key).get_string());
        if (found == null || working) return;
        var person = (!) found;
        switch (action.name) {
        case "send-file": send_file_again(person); break;
        case "invite-again": start_invite(person.login); break;
        case "remove": confirm_removal(person); break;
        case "cancel-invitation": confirm_cancelling(person); break;
        }
    }

    private void confirm_removal(Person person) {
        confirm("Remove %s?".printf(person.login),
                "They stop getting changes, on all their devices. What they already have stays with them.",
                "Remove", () => { remove_person.begin((!) person.member); });
    }

    private void confirm_cancelling(Person person) {
        confirm("Cancel %s's Invitation?".printf(person.login),
                "The file you sent them stops working. You can invite them again.",
                "Cancel Invitation", () => { cancel_invitation.begin((!) person.invitation); });
    }

    private void confirm(string title, string body, string action, owned Confirmed confirmed) {
        var dialog = new Adw.AlertDialog(title, body);
        dialog.add_response("keep", "Keep");
        dialog.add_response("confirm", action);
        dialog.set_response_appearance("confirm", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("keep");
        dialog.set_close_response("keep");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            confirming = null;
            if (response == "confirm") confirmed();
        }));
        confirming = dialog;
        dialog.present(page);
    }

    internal async void remove_person(GitHubContributor member) {
        if (!begin_work()) return;
        string message;
        try {
            var result = yield ((!) github).remove_github_contributor(project.project_id, member.account_id);
            message = GitHubSharingText.removed(member.login, result);
        } catch (Error e) {
            message = "Couldn't remove %s: %s".printf(member.login, e.message);
        }
        yield finish_work(message);
    }

    internal async void cancel_invitation(GitHubInvitation invitation) {
        if (!begin_work()) return;
        string message;
        try {
            var outcome = yield ((!) github).cancel_github_invitation(project.project_id, invitation);
            message = GitHubSharingText.cancelled(invitation.login, outcome);
        } catch (Error e) {
            message = "Couldn't cancel %s's invitation: %s".printf(invitation.login, e.message);
        }
        yield finish_work(message);
    }

    // One change at a time, then everything is read again: what GitHub has now is what counts.
    private bool begin_work() {
        if (working || github == null) return false;
        working = true;
        render();
        return true;
    }

    private async void finish_work(string message) {
        working = false;
        said(message);
        yield refresh();
    }
}

}
