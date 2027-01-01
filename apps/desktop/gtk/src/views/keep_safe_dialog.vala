namespace HolderLinux {

// Keep Your Cards Safe: signs in to GitHub or gets let in to another Git server, asks which projects to put there, does it, and offers
// Home's recovery file. The setup carries on when this is closed.
public class KeepSafeDialog : Adw.Dialog {
    private class StageRow : Adw.ActionRow {
        public SafeProject item { get; private set; }
        private Gtk.Stack mark = new Gtk.Stack() { valign = Gtk.Align.CENTER };

        public StageRow(SafeProject item) {
            this.item = item;
            use_markup = false;
            title = item.project.label;
            mark.add_named(new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0), "none");
            mark.add_named(new Gtk.Spinner() { spinning = true }, "busy");
            mark.add_named(new Gtk.Image.from_icon_name("object-select-symbolic"), "done");
            mark.add_named(new Gtk.Image.from_icon_name("dialog-warning-symbolic"), "problem");
            add_suffix(mark);
            render();
        }

        public void render() {
            subtitle = KeepSafeDialog.stage_text(item);
            switch (item.stage) {
            case SafeStage.WAITING: mark.visible_child_name = "none"; break;
            case SafeStage.MAKING:
            case SafeStage.SYNCING: mark.visible_child_name = "busy"; break;
            case SafeStage.SYNCED: mark.visible_child_name = "done"; break;
            default: mark.visible_child_name = "problem"; break;
            }
        }
    }

    private class ChoiceRow : Adw.ActionRow {
        private SafeProject item;
        public Gtk.CheckButton tick { get; private set; }

        public ChoiceRow(SafeProject item, ServerPlace? place) {
            this.item = item;
            use_markup = false;
            title = item.project.label;
            tick = new Gtk.CheckButton() { valign = Gtk.Align.CENTER, active = item.included || item.always_included };
            tick.sensitive = !item.always_included;
            if (item.always_included) subtitle = "Always included. It holds the keys to your other projects.";
            else if (!item.encrypted) subtitle = place == null || ((!) place).on_gitlab
                ? "Not encrypted, so %s could read its cards.".printf(place != null ? ((!) place).owner : "GitHub")
                : "Not encrypted, so whoever runs the server could read its cards, and so could anyone if the server " +
                  "makes the repository public.";
            tick.toggled.connect(() => { this.item.included = tick.active; });
            add_prefix(tick);
            activatable_widget = tick;
        }
    }

    private class AddressRow : Adw.EntryRow {
        public SafeProject item { get; private set; }

        public AddressRow(SafeProject item) {
            this.item = item;
            use_markup = false;
            title = item.project.label;
            text = item.address;
        }
    }
    private const string ALL_ONLY_HERE = "Your cards are only on this computer. If it's lost or broken, so are they.";

    private GuidedSetup setup;
    private ServerAccess access;
    private GitHubAccountBox account;
    private IUriLauncher launcher;
    private ITextClipboard clipboard;
    private Adw.NavigationView pages = new Adw.NavigationView();
    private Adw.NavigationPage start_page;

    internal Gtk.Button github_btn { get; private set; }
    private Gtk.Label start_note = text_label("");
    private Gtk.Label start_heading = heading(ALL_ONLY_HERE);
    private Gtk.Label code_label = text_label("");
    private Gtk.Label sign_in_note = text_label("");
    internal Gtk.Button open_code_btn { get; private set; }
    internal Gtk.Button retry_code_btn { get; private set; }
    internal Gtk.Button start_btn { get; private set; }
    // Another Git server, or GitLab. What was typed is kept for when they come back to the page.
    private bool on_gitlab = false;
    private bool checking = false;
    private string[] typed = { "", "" };
    private ServerKeyRow key_row;
    internal Gtk.Button key_btn { get { return key_row.button; } }
    internal Adw.EntryRow place_entry { get; private set; }
    private Gtk.Label place_note = text_label("");
    private ServerQuestion question;
    internal Gtk.Button trust_btn { get { return question.trust_btn; } }
    internal Gtk.Button own_btn { get; private set; }
    internal Gtk.Button place_btn { get; private set; }
    private Gee.ArrayList<AddressRow> address_rows = new Gee.ArrayList<AddressRow>();
    private Gtk.Label address_note = text_label("");
    internal Gtk.Button addresses_btn { get; private set; }
    private Gtk.Label run_note = text_label("");
    private Gtk.Box allow_box;
    private Gtk.Label allow_note = text_label("");
    internal Gtk.Button allow_btn { get; private set; }
    internal Gtk.Button skip_btn { get; private set; }
    private Adw.PreferencesGroup stages;
    private Gee.ArrayList<StageRow> stage_rows = new Gee.ArrayList<StageRow>();
    internal Gtk.Button again_btn { get; private set; }
    internal Gtk.Button addresses_again_btn { get; private set; }
    internal Gtk.Button continue_btn { get; private set; }
    internal Gtk.Button recovery_btn { get; private set; }

    // Home's file, to be saved by whoever can ask for its password.
    public signal void recovery_file_requested(Project home);

    public KeepSafeDialog(GuidedSetup setup, GitHubAccountBox account, ServerAccess access,
                          IUriLauncher launcher, ITextClipboard clipboard) {
        Object(title: "Keep Your Cards Safe", content_width: 520, content_height: 620, width_request: 340, height_request: 300);
        this.setup = setup;
        this.account = account;
        this.access = access;
        this.launcher = launcher;
        this.clipboard = clipboard;
        child = pages;
        start_page = build_start();
        pages.add(start_page);
        pages.popped.connect(page_left);
        account.changed.connect(render_sign_in);
        account.account_changed.connect(signed_in);
        setup.changed.connect(render_run);
        closed.connect(stop);
        if (setup.running) pages.replace({ build_run() });
        else say_what_is_missing.begin();
    }

    // Somebody may come back for what was left, or only for the recovery file.
    private async void say_what_is_missing() {
        try {
            yield setup.load();
        } catch (Error e) {
            debug("projects: %s", e.message); // Continuing says why, if it still doesn't work.
            return;
        }
        var only_here = 0;
        foreach (var item in setup.projects) {
            if (!item.connected) only_here++;
        }
        if (only_here == 0 && setup.home != null) {
            start_heading.label = setup.projects.is_empty
                ? "All your projects have a copy on a server."
                : "All your projects have a server, but some haven't been sent there yet.";
        } else if (only_here < setup.projects.size + setup.synced_before.size) {
            start_heading.label = "Some of your cards are only on this computer. If it's lost or broken, so are they.";
        } else {
            start_heading.label = ALL_ONLY_HERE;
        }
    }

    internal string shown_page() {
        return pages.visible_page.tag;
    }

    internal static string stage_text(SafeProject item) {
        switch (item.stage) {
        case SafeStage.MAKING: return "Getting its repository ready…";
        case SafeStage.SYNCING: return "Sending your cards…";
        case SafeStage.SYNCED: return "Synced";
        case SafeStage.SYNC_LATER:
            return "Its repository is ready, but the first sync didn't finish. Holder tries again by itself.\n" + item.problem;
        case SafeStage.FAILED: return "Still only on this device.\n" + item.problem;
        default: return "Waiting";
        }
    }

    private bool gone = false;

    private void stop() {
        gone = true;
        account.cancel.begin();
        setup.stop_waiting();
    }

    private void page_left(Adw.NavigationPage page) {
        if (page.tag == "sign-in") account.cancel.begin();
    }

    // Where to keep them

    private Adw.NavigationPage build_start() {
        var card = new Gtk.Box(Gtk.Orientation.VERTICAL, 14);
        card.add_css_class("card");
        var inside = new Gtk.Box(Gtk.Orientation.VERTICAL, 14) {
            margin_top = 18, margin_bottom = 18, margin_start = 18, margin_end = 18
        };
        inside.append(text_label("GitHub is a free online service owned by Microsoft. Holder does the rest, and you can " +
                                 "make an account on the way."));
        github_btn = main_button("Continue with GitHub (Recommended)");
        github_btn.clicked.connect(() => { continue_with_github.begin(); });
        inside.append(github_btn);
        card.append(inside);

        var gitlab = place_row("GitLab", "Like GitHub, but run by another company. You add this computer's public key " +
                                         "there yourself.");
        gitlab.activated.connect(() => { show_place(true); });
        var other = place_row("Another Git Server (Advanced)", "For your own server or another provider. You add this " +
                                                               "computer's public key there yourself.");
        other.activated.connect(() => { show_place(false); });
        var others = new Adw.PreferencesGroup();
        others.add(gitlab);
        others.add(other);

        start_note.visible = false;
        return page("start", "Keep Your Cards Safe", {
            start_heading,
            text_label("Holder can keep a private copy of every project on a server, and keep it up to date as you write. " +
                       "Nobody else is given access. Sharing is a separate step, if you ever want it."),
            start_note, card, others
        }, {});
    }

    internal void show_place(bool gitlab) {
        pages.push(build_place(gitlab));
    }

    private static Adw.ActionRow place_row(string title, string subtitle) {
        var row = new Adw.ActionRow() { title = title, subtitle = subtitle, activatable = true };
        row.add_prefix(new Gtk.Image.from_icon_name("network-server-symbolic"));
        row.add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic"));
        return row;
    }

    internal async void continue_with_github() {
        github_btn.sensitive = false;
        go_to(null);
        try {
            if (!setup.available) throw new IOError.FAILED("Holder isn't ready yet.");
            yield setup.load();
            yield account.refresh();
            // They may have closed the window or gone elsewhere meanwhile.
            if (gone || pages.visible_page != start_page) {
                github_btn.sensitive = true;
                return;
            }
            start_note.visible = false;
            if (account.signed_in) {
                choose_projects();
            } else {
                pages.push(build_sign_in());
                account.sign_in.begin();
            }
        } catch (Error e) {
            start_note.label = "Couldn't start. %s".printf(e.message);
            start_note.visible = true;
        }
        github_btn.sensitive = true;
    }

    private void go_to(ServerPlace? place) {
        setup.place = place;
        setup.by_hand = false;
    }

    // GitLab or another server

    private Adw.NavigationPage build_place(bool gitlab, string note = "") {
        on_gitlab = gitlab;
        access.forget_stranger();
        key_row = new ServerKeyRow(access, launcher, clipboard, gitlab);
        key_row.said.connect(say_place);
        var let_in = new Adw.PreferencesGroup() {
            title = "1. Let This Computer In",
            description = gitlab
                ? "Sign in to GitLab or make an account, then add this public key there. You only do it once."
                : "Add this public key to your account on the server. You only do it once."
        };
        let_in.add(key_row);

        place_entry = new Adw.EntryRow() {
            title = gitlab ? "GitLab username" : "Address, like git@example.com:alice", text = typed[gitlab ? 0 : 1]
        };
        place_entry.changed.connect(place_typed);
        place_entry.entry_activated.connect(() => { try_place.begin(); });
        var where = new Adw.PreferencesGroup() {
            title = gitlab ? "2. Say Who You Are" : "2. Say Where Your Projects Go",
            description = gitlab
                ? "Holder makes a private repository on your account for each project."
                : "Your account's SSH address. Holder makes a repository there for each project, if the server allows it."
        };
        where.add(place_entry);

        place_note = text_label(note);
        place_note.selectable = true;
        question = new ServerQuestion();
        question.trusted.connect(trust_server);
        own_btn = new Gtk.Button.with_label("Use Repositories I Made Myself") { halign = Gtk.Align.START };
        own_btn.clicked.connect(use_own_repositories);
        place_btn = main_button("Continue");
        place_btn.clicked.connect(() => { try_place.begin(); });
        render_place();
        return page(gitlab ? "gitlab" : "server", gitlab ? "GitLab" : "Another Git Server",
                    { let_in, where, place_note, question, own_btn }, { place_btn });
    }

    private void render_place() {
        var has_key = access.public_key != "";
        key_row.render();
        place_note.visible = place_note.label != "";
        question.ask(checking ? null : access.stranger);
        // It answered, but not in words Holder knows. Perhaps only because the repository isn't there.
        own_btn.visible = !on_gitlab && !checking && access.status == "unknown_error";
        place_entry.sensitive = !checking;
        // Trusting the server is what comes next, when that's being asked.
        place_btn.sensitive = !checking && access.stranger == null && has_key && place_entry.text.strip() != "";
    }

    private void say_place(string note) {
        place_note.label = note;
        render_place();
    }

    private void place_typed() {
        typed[on_gitlab ? 0 : 1] = place_entry.text;
        // What was said is about the address before.
        access.forget_stranger();
        say_place("");
    }

    private void trust_server() {
        try {
            access.trust();
            render_place();
            try_place.begin();
        } catch (Error e) {
            say_place("Couldn't remember the server: %s".printf(e.message));
        }
    }

    internal async void try_place() {
        if (checking || !place_btn.sensitive) return;
        var problem = "";
        var place = on_gitlab ? ServerPlace.gitlab(place_entry.text) : ServerPlace.at(place_entry.text, out problem);
        if (place == null) {
            say_place(on_gitlab ? "That doesn't look like a GitLab username." : problem);
            return;
        }
        var asked_from = pages.visible_page;
        checking = true;
        say_place("Checking that %s lets this computer in…".printf(on_gitlab ? "GitLab" : "the server"));
        try {
            problem = yield setup.try_place(access, (!) place);
        } catch (Error e) {
            problem = "Couldn't check. %s".printf(e.message);
        }
        checking = false;
        // They may have gone back while it was being checked.
        if (pages.visible_page != asked_from) return;
        say_place(problem);
        if (problem != "") return;
        go_to(place);
        choose_projects();
    }

    private void use_own_repositories() {
        string problem;
        var place = ServerPlace.at(place_entry.text, out problem);
        if (place == null) return;
        go_to(place);
        setup.by_hand = true;
        choose_projects();
    }

    // The server let this device in, but didn't make a repository.
    private void server_refused() {
        if (((!) setup.place).on_gitlab) {
            pages.replace({ start_page, build_place(true, "GitLab didn't make a repository there. Check that the " +
                                                          "username is yours.") });
        } else {
            pages.replace({ start_page, build_place(false), build_by_hand(true) });
        }
    }

    private void change_addresses() {
        pages.replace({ start_page, build_place(false), build_by_hand(false) });
    }

    // Repositories somebody has to make

    private Adw.NavigationPage build_by_hand(bool was_refused) {
        address_rows.clear();
        var group = new Adw.PreferencesGroup() {
            description = "Make an empty private repository there for each project, then paste its SSH address. Home is " +
                          "needed. You can add the others later."
        };
        foreach (var item in setup.projects) {
            if (item.connected || (!item.included && !item.always_included)) continue;
            var row = new AddressRow(item);
            row.changed.connect(render_addresses);
            address_rows.add(row);
            group.add(row);
        }
        address_note = text_label("");
        addresses_btn = main_button("Check and Sync");
        addresses_btn.clicked.connect(use_addresses);
        render_addresses();
        return page("by-hand", "Make the Repositories", {
            heading(was_refused ? "This server let Holder in, but didn't make a repository."
                                : "Tell Holder where each project goes."),
            text_label(was_refused
                ? "Many servers don't let programs make them. If yours does, go back and check the address."
                : "Holder checks each address before it sends anything."),
            group, address_note
        }, { addresses_btn });
    }

    private void render_addresses() {
        var any = false;
        var home_missing = false;
        foreach (var row in address_rows) {
            var given = row.text.strip() != "";
            any = any || given;
            home_missing = home_missing || (row.item.always_included && !given);
        }
        address_note.visible = false;
        addresses_btn.sensitive = any && !home_missing;
    }

    private void use_addresses() {
        string host, port;
        foreach (var row in address_rows) {
            var address = KeepSafeText.ssh_address(row.text);
            if (address != "" && !ServerIdentity.parse_address(address, out host, out port)) {
                address_note.label = KeepSafeText.is_web_address(address) ? KeepSafeText.WEB_ADDRESS
                    : "“%s” doesn't look like a repository's address. It should be like git@example.com:alice/notes.git."
                        .printf(address);
                address_note.visible = true;
                return;
            }
        }
        foreach (var row in address_rows) row.item.address = KeepSafeText.ssh_address(row.text);
        setup.by_hand = true;
        pages.replace({ build_run() });
        setup.run.begin();
    }

    // Signing in

    private Adw.NavigationPage build_sign_in() {
        code_label = text_label("");
        code_label.add_css_class("title-1");
        code_label.xalign = 0.5f;
        code_label.selectable = true;
        sign_in_note = text_label("");
        open_code_btn = main_button("Copy Code and Open GitHub");
        open_code_btn.clicked.connect(() => {
            clipboard.set_text(account.user_code);
            account.open_verification_page();
        });
        retry_code_btn = main_button("Try Again");
        retry_code_btn.clicked.connect(() => { account.sign_in.begin(); });
        var built = page("sign-in", "Sign In to GitHub", {
            text_label("GitHub will open in your browser. Sign in or make an account, then enter this code. Holder " +
                       "carries on by itself."),
            code_label, sign_in_note
        }, { open_code_btn, retry_code_btn });
        render_sign_in();
        return built;
    }

    private void render_sign_in() {
        if (open_code_btn == null) return;
        var code = account.user_code;
        code_label.label = code;
        open_code_btn.visible = code != "" || !account.has_trouble;
        open_code_btn.sensitive = code != "";
        retry_code_btn.visible = !open_code_btn.visible;
        sign_in_note.label = account.trouble;
        sign_in_note.visible = account.has_trouble;
    }

    private void signed_in() {
        if (account.signed_in && shown_page() == "sign-in") choose_projects();
    }

    // Which projects

    private void choose_projects() {
        // With nothing to ask, this starts to send.
        if (gone) return;
        var left = 0;
        var choices = 0;
        foreach (var item in setup.projects) {
            if (item.connected) continue;
            left++;
            if (!item.always_included) choices++;
        }
        if (left > 0 && choices == 0) {
            // Only Home, which always goes: there's nothing to ask.
            if (setup.by_hand) {
                pages.replace({ start_page, build_by_hand(false) });
            } else {
                run_setup();
            }
            return;
        }
        pages.replace({ start_page, left == 0 ? build_nothing_left() : build_projects() });
    }

    private void run_setup() {
        pages.replace({ build_run() });
        setup.run.begin();
    }

    private Adw.NavigationPage build_projects() {
        var group = new Adw.PreferencesGroup() {
            description = "Untick any you want to keep only on this computer. If you lose it, you lose those cards."
        };
        string[] unsent = {};
        foreach (var item in setup.projects) {
            if (item.connected) unsent += item.project.label;
            else group.add(new ChoiceRow(item, setup.place));
        }
        start_btn = main_button(setup.by_hand ? "Continue" : "Keep Them Safe");
        start_btn.clicked.connect(() => {
            if (setup.by_hand) {
                pages.push(build_by_hand(false));
                return;
            }
            run_setup();
        });
        var account_name = setup.place != null ? ((!) setup.place).account : "your GitHub account";
        Gtk.Widget[] parts = {
            heading(setup.place == null || ((!) setup.place).on_gitlab
                ? "Holder will keep these projects in private repositories on %s.".printf(account_name)
                : "Holder will keep these projects in repositories on %s.".printf(account_name)), group,
            what_they_see()
        };
        if (!setup.synced_before.is_empty) parts += dim_label("Already on a server: %s.".printf(names_of(setup.synced_before)));
        if (unsent.length > 0)
            parts += dim_label("They have a server, but nothing was sent yet, so Holder tries again: %s.".printf(string.joinv(", ", unsent)));
        return page("projects", "Your Projects", parts, { start_btn });
    }

    private Gtk.Widget what_they_see() {
        return dim_label("Encrypted projects are locked before they leave this computer. %s can see their names, but not your cards."
            .printf(setup.place == null ? "GitHub" : ((!) setup.place).on_gitlab ? "GitLab" : "Whoever runs the server"));
    }

    private Adw.NavigationPage build_nothing_left() {
        start_btn = main_button("Continue");
        start_btn.clicked.connect(() => {
            pages.replace({ build_run() });
            setup.run.begin();
        });
        return page("projects", "Your Projects", {
            heading("Every project here already has a server."),
            text_label("Next, Holder makes sure that everything was sent and that Home is up to date, so that you can " +
                       "save a recovery file.")
        }, { start_btn });
    }

    private static string names_of(Gee.List<Project> projects) {
        string[] names = {};
        foreach (var project in projects) names += project.label;
        return string.joinv(", ", names);
    }

    // Doing it

    private Adw.NavigationPage build_run() {
        run_note = text_label("");
        allow_note = text_label("");
        allow_btn = main_button("Open GitHub");
        allow_btn.clicked.connect(open_github);
        skip_btn = new Gtk.Button.with_label("Skip This Project");
        skip_btn.add_css_class("flat");
        skip_btn.clicked.connect(() => { setup.skip(); });
        allow_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        allow_box.append(allow_note);
        allow_box.append(allow_btn);
        allow_box.append(skip_btn);
        stages = new Adw.PreferencesGroup();
        stage_rows.clear();
        foreach (var item in setup.projects) {
            if (!setup.chosen(item)) continue;
            var row = new StageRow(item);
            stage_rows.add(row);
            stages.add(row);
        }
        again_btn = new Gtk.Button.with_label("Try Again");
        again_btn.add_css_class("pill");
        again_btn.clicked.connect(() => { setup.run.begin(); });
        addresses_again_btn = new Gtk.Button.with_label("Change Addresses…");
        addresses_again_btn.add_css_class("pill");
        addresses_again_btn.clicked.connect(change_addresses);
        continue_btn = main_button("Continue");
        continue_btn.clicked.connect(() => {
            pages.replace({ setup.home_is_safe ? build_recovery() : build_done(false) });
        });
        var built = page("run", "Making It Safe", { run_note, allow_box, stages, what_they_see() }, { continue_btn, again_btn, addresses_again_btn });
        render_run();
        return built;
    }

    private void render_run() {
        if (continue_btn == null) return;
        if (setup.refused && shown_page() == "run") {
            server_refused();
            return;
        }
        var synced = 0;
        var failed = 0;
        var no_repository = 0;
        foreach (var row in stage_rows) {
            row.render();
            if (row.item.stage == SafeStage.SYNCED) synced++;
            if (row.item.stage == SafeStage.FAILED || row.item.stage == SafeStage.SYNC_LATER) failed++;
            if (row.item.stage == SafeStage.FAILED && !row.item.connected) no_repository++;
        }
        var asked = setup.needs;
        allow_box.visible = asked != null;
        if (asked != null) {
            allow_note.label = GitHubSharingText.setup_needed((!) asked);
            // Without the app on the account, no project can be put there.
            skip_btn.visible = ((!) asked).repository != "";
        }
        if (asked != null) run_note.label = "GitHub needs something from you first.";
        else if (setup.running) run_note.label = "You can close this and keep writing. Holder carries on.";
        else if (synced < stage_rows.size) run_note.label = "%d of %d synced.".printf(synced, stage_rows.size);
        else if (setup.home_is_safe) run_note.label = "Everything here is synced.";
        else run_note.label = ("Home couldn't sync just now. It has the keys to your other projects, so their copies " +
                               "can't be relied on until it does.\n" + setup.home_problem).strip();
        again_btn.visible = !setup.running && setup.home != null && (failed > 0 || !setup.home_is_safe);
        addresses_again_btn.visible = !setup.running && setup.by_hand && no_repository > 0;
        continue_btn.sensitive = !setup.running;
    }

    private void open_github() {
        try {
            setup.open_github(launcher);
        } catch (Error e) {
            allow_note.label = "Couldn't open the browser. Go to %s.".printf(setup.needs != null ? ((!) setup.needs).url : "GitHub");
        }
    }

    // Home's recovery file

    private Adw.NavigationPage build_recovery() {
        recovery_btn = main_button("Save Recovery File…");
        recovery_btn.clicked.connect(() => {
            if (setup.home != null) recovery_file_requested((!) setup.home);
        });
        var later = new Gtk.Button.with_label("Later");
        later.add_css_class("flat");
        later.clicked.connect(() => { pages.replace({ build_done(false) }); });
        return page("recovery", "One More Thing", {
            heading("Without a recovery file, you could be locked out."),
            text_label("The copies are locked, and the key is on this computer. If you lost it and had no other device " +
                       "with your projects, you'd have the copies but couldn't read them."),
            text_label("This one file brings back all your synced projects. Keep it somewhere else, such as a USB stick " +
                       "or a password manager. " +
                       "Anyone who has both the file and its password can open your cards.")
        }, { recovery_btn, later });
    }

    public void recovery_file_saved() {
        if (shown_page() == "recovery") pages.replace({ build_done(true) });
    }

    private Adw.NavigationPage build_done(bool saved) {
        var left = new Adw.PreferencesGroup() { title = "Not Synced Yet" };
        var unsafe_ones = 0;
        foreach (var item in setup.projects) {
            if (item.stage == SafeStage.SYNCED) continue;
            left.add(new Adw.ActionRow() {
                use_markup = false, title = item.project.label,
                subtitle = item.connected ? "Nothing was sent from this computer yet. Holder tries again by itself"
                                          : "Only on this device"
            });
            unsafe_ones++;
        }
        left.visible = unsafe_ones > 0;
        string title, details;
        if (saved) {
            title = "You can lose this computer without losing your synced cards.";
            details = "To get them back, install Holder, choose “I already use Holder” and open your recovery file.";
            if (setup.place != null) {
                details += " %s has to let the new computer in first. Holder shows you how, so make sure you can still sign in there."
                    .printf(((!) setup.place).on_gitlab ? "GitLab" : "Your server");
            }
        } else if (setup.home_is_safe) {
            title = "Your cards are synced, but you have no recovery file.";
            details = "If this is your only device and you lose it, you lose your cards. You can save one " +
                "at any time in Preferences, under Sync.";
        } else {
            title = "Home isn't synced yet.";
            details = "It holds the keys to your other projects, so don't rely on the copies until it is. Come back " +
                "here from Preferences, under Sync, to try again.";
        }
        var back = main_button("Back to My Cards");
        back.clicked.connect(() => { close(); });
        return page("done", saved && unsafe_ones == 0 ? "All Set" : "Nearly There",
                    { heading(title), text_label(details), left }, { back });
    }

    // Pieces

    private static Adw.NavigationPage page(string tag, string title, Gtk.Widget[] parts, Gtk.Button[] buttons) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24
        };
        foreach (var part in parts) box.append(part);
        var view = new Adw.ToolbarView() {
            content = new Gtk.ScrolledWindow() { child = box, hscrollbar_policy = Gtk.PolicyType.NEVER, vexpand = true }
        };
        view.add_top_bar(new Adw.HeaderBar());
        if (buttons.length > 0) {
            var foot = new Gtk.Box(Gtk.Orientation.VERTICAL, 8) {
                margin_top = 12, margin_bottom = 18, margin_start = 24, margin_end = 24
            };
            foreach (var button in buttons) foot.append(button);
            view.add_bottom_bar(foot);
        }
        return new Adw.NavigationPage(view, title) { tag = tag };
    }

    private static Gtk.Button main_button(string label) {
        var button = new Gtk.Button.with_label(label);
        button.add_css_class("suggested-action");
        button.add_css_class("pill");
        return button;
    }

    private static Gtk.Label text_label(string text) {
        return new Gtk.Label(text) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
    }

    private static Gtk.Label heading(string text) {
        var label = text_label(text);
        label.add_css_class("title-4");
        return label;
    }

    private static Gtk.Label dim_label(string text) {
        var label = text_label(text);
        label.add_css_class("dim-label");
        return label;
    }
}

}
