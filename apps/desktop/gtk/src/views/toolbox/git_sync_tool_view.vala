namespace HolderLinux {

public class GitSyncToolView : Object, IToolShellAdapter {

    private IHolderApi? api;
    private GitSyncController controller;
    private Gtk.SingleSelection? project_selection;

    private Gtk.Entry git_remote_entry;
    private Gtk.Entry git_branch_entry;
    private Gtk.Button git_manual_save_btn;
    private Gtk.Label git_manual_status_label;
    private Gtk.DropDown git_provider_dropdown;
    private Gtk.StringList git_provider_name_model;
    private Gee.ArrayList<GitProviderCatalogEntry> git_provider_entries = new Gee.ArrayList<GitProviderCatalogEntry>();
    private Gee.ArrayList<string> git_provider_transport_choices = new Gee.ArrayList<string>();
    private Gtk.DropDown git_provider_transport_dropdown;
    private Gtk.Entry git_provider_namespace_entry;
    private Gtk.Entry git_provider_repo_entry;
    private Gtk.Box git_provider_host_row;
    private Gtk.Entry git_provider_host_entry;
    private Gtk.Entry git_provider_remote_entry;
    private Gtk.Entry git_provider_branch_entry;
    private Gtk.Label git_provider_status_label;
    private Gtk.Label git_provider_template_label;
    private Gtk.Button git_provider_apply_btn;
    private Gtk.Stack git_sync_stack;
    private Gtk.Stack git_start_state_stack;
    private Gtk.Button git_setup_cancel_btn;
    private Gtk.Box git_create_repository_box;
    private Project? displayed_git_project;
    private bool leaving_edit = false;
    private Gtk.Label git_configured_project_label;
    private Gtk.Label git_configured_repository_label;
    private Gtk.Label git_configured_remote_label;
    private Gtk.Label git_configured_status_label;
    private Gtk.Label git_configured_detail_label;
    private Gtk.Button git_configured_sync_btn;
    private Gtk.Button git_configured_open_btn;
    private Gtk.Button git_configured_copy_btn;
    private Gtk.Button git_configured_change_btn;
    private Gtk.Button git_configured_disconnect_btn;
    private Gtk.Box conflict_panel;
    private Gtk.Box conflict_rows;
    private Gee.ArrayList<GitConflictCopy> shown_conflicts = new Gee.ArrayList<GitConflictCopy>();
    private string? conflict_project_id;
    private uint conflict_refresh_timer;
    private bool conflict_refresh_running;
    private GitSyncProjectState project_state = new GitSyncProjectState();
    private string git_configured_web_url = "";
    private Gtk.Label git_gh_cli_status_label;
    private Gtk.Button git_gh_cli_auto_btn;
    private Gtk.Button git_gh_cli_guided_btn;
    private Gtk.Entry git_guided_username_entry;
    private Gtk.Button git_guided_next_btn;
    private Gtk.Label git_guided_ssh_status_label;
    private Gtk.Entry git_guided_email_entry;
    private Gtk.Button git_guided_generate_key_btn;
    private Gtk.Button git_guided_copy_key_btn;
    private Gtk.TextView git_guided_pubkey_view;
    private Gtk.Entry git_guided_repo_name_entry;
    private Gtk.Label git_guided_repo_mode_label;
    private Gtk.Label git_guided_repo_manual_label;
    private Gtk.LinkButton git_guided_repo_create_link;
    private Gtk.Label git_guided_repo_manual_instructions_label;
    private Gtk.Label git_guided_repo_status_label;
    private Gtk.Button git_guided_repo_next_btn;
    private Gtk.Label git_guided_push_intro_label;
    private Gtk.Label git_guided_push_status_label;
    private Gtk.Button git_guided_push_btn;
    private string git_guided_part4_username = "";
    private string git_guided_part4_repo_name = "";
    private string git_guided_part4_project_id = "";
    private Gtk.Box git_guided_missing_key_box;
    private Gtk.Box git_guided_key_ready_box;
    private Gtk.Button git_guided_open_keys_btn;
    private string git_guided_public_key = "";
    private bool git_guided_check_running = false;
    private bool git_guided_github_authenticated = false;
    private Gtk.Button git_guided_create_repo_cli_btn;
    private bool git_gh_available = false;
    private bool git_gh_authenticated = false;
    private string git_gh_login = "";
    private bool auto_check_github_cli;
    private IUriLauncher uri_launcher;
    private ITextClipboard clipboard;
    private IScheduler scheduler;
    private string? home_directory_override;
    private uint cli_check_serial = 0;
    private ulong project_selection_handler_id = 0;

    internal GitHubAccessSection github_access;
    internal CardTitlesSection card_titles;
    internal KeepSafeSection keep_safe;
    private Gtk.ToggleButton more_ways_btn;
    private Gtk.Label what_is_safe_label;
    private Gtk.Button save_recovery_btn;
    public Gtk.Widget widget { get; private set; }
    public string tool_id {
        owned get { return "git"; }
    }
    public string tool_label {
        owned get { return "Git Sync"; }
    }

    public signal void error_reported(string title, string details);
    public signal void toast_requested(string message);
    public signal void repository_history_changed(string project_id);
    public signal void project_pulled(string project_id);
    public signal void save_recovery_file_requested();
    public signal void conflict_card_open_requested(string project_id, string card_id);
    public signal void compare_conflict_requested(string project_id, string original_id, string copy_id);
    public signal void activity_requested(string kind,
                                          string message,
                                          string? project_id,
                                          string? card_id,
                                          ActivityDetails? details);

    // The service, launcher, clipboard and home directory default to the real implementations, so
    // callers are unchanged; tests pass fakes so they need no gh/git/ssh, browser, display clipboard
    // or real ~/.ssh. An empty home_directory means "no home directory available".
    public GitSyncToolView(bool auto_check_github_cli = true,
                           GitSyncService? service = null,
                           IUriLauncher? uri_launcher = null,
                           ITextClipboard? clipboard = null,
                           string? home_directory = null,
                           IScheduler? scheduler = null) {
        this.auto_check_github_cli = auto_check_github_cli;
        this.uri_launcher = uri_launcher ?? new AppInfoUriLauncher();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        this.scheduler = scheduler ?? new MainLoopScheduler();
        this.home_directory_override = home_directory;
        controller = new GitSyncController(service);
        controller.activity_requested.connect((kind, message, project_id, card_id, details) => {
            activity_requested(kind, message, project_id, card_id, details);
        });
        card_titles = new CardTitlesSection();
        card_titles.error_reported.connect((title, details) => { error_reported(title, details); });
        github_access = new GitHubAccessSection(this.uri_launcher);
        github_access.toast_requested.connect((message) => { toast_requested(message); });
        github_access.sync_requested.connect(() => { sync_configured_project.begin(); });
        keep_safe = new KeepSafeSection(controller, this.uri_launcher, this.clipboard, this.home_directory());
        keep_safe.toast_requested.connect((message) => { toast_requested(message); });
        keep_safe.connected.connect((project, pulled, problem) => {
            finish_keeping_safe.begin(project, pulled, problem);
        });
        widget = build_git_sync_tab();
    }

    public Gtk.Widget get_content_widget() {
        return widget;
    }

    public Gtk.Widget? get_actions_widget() {
        return null;
    }

    public ToolScopeSnapshot get_scope_snapshot(Project? selected_project, CardSummary? selected_card) {
        return ToolScopePresenter.snapshot(tool_id, tool_label, selected_project, selected_card);
    }

    public async bool navigate_to_projects_root(string? selected_project_id) {
        if (git_sync_stack != null) {
            git_sync_stack.set_visible_child_name("start");
        }
        project_state.editing_remote = false;
        refresh_git_configured_state.begin();
        return true;
    }

    public async bool navigate_to_project_root(string project_id) {
        if (git_sync_stack != null) {
            git_sync_stack.set_visible_child_name("start");
        }
        project_state.editing_remote = false;
        refresh_git_configured_state.begin();
        return true;
    }

    public async bool navigate_to_card(string card_id) {
        if (git_sync_stack != null) {
            git_sync_stack.set_visible_child_name("start");
        }
        project_state.editing_remote = false;
        refresh_git_configured_state.begin();
        return true;
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        github_access.set_api_client(api);
        card_titles.set_api_client(api);
        keep_safe.set_api_client(api);
        refresh_git_configured_state.begin();
    }

    public void set_settings(Settings? settings) {
        controller.set_settings(settings);
        refresh_guided_github_username();
        check_github_cli_state.begin();
    }

    public void set_project_selection(Gtk.SingleSelection? project_selection) {
        if (this.project_selection != null && project_selection_handler_id != 0) {
            this.project_selection.disconnect(project_selection_handler_id);
        }
        project_selection_handler_id = 0;
        this.project_selection = project_selection;
        if (this.project_selection != null) {
            project_selection_handler_id = this.project_selection.notify["selected"].connect(() => {
                project_state.editing_remote = false;
                refresh_guided_repo_name_default();
                refresh_provider_setup_defaults();
                refresh_git_configured_state.begin();
            });
        }
        refresh_guided_repo_name_default();
        refresh_provider_setup_defaults();
        refresh_git_configured_state.begin();
    }

    private Gtk.Widget build_git_sync_tab() {
        git_sync_stack = new Gtk.Stack();
        git_sync_stack.set_transition_type(Gtk.StackTransitionType.SLIDE_LEFT_RIGHT);
        git_sync_stack.set_vexpand(true);
        git_sync_stack.set_hexpand(true);

        var start_page = build_git_sync_start_page();
        git_sync_stack.add_named(start_page, "start");

        var guided_page = build_git_sync_guided_part1_page();
        git_sync_stack.add_named(guided_page, "guided-part1");
        var guided_ssh_page = build_git_sync_guided_part2_page();
        git_sync_stack.add_named(guided_ssh_page, "guided-part2");
        var guided_repo_page = build_git_sync_guided_part3_page();
        git_sync_stack.add_named(guided_repo_page, "guided-part3");
        var guided_push_page = build_git_sync_guided_part4_page();
        git_sync_stack.add_named(guided_push_page, "guided-part4");
        var provider_page = build_git_sync_provider_page();
        git_sync_stack.add_named(provider_page, "provider");
        git_sync_stack.set_visible_child_name("start");

        return git_sync_stack;
    }

    private Gtk.Widget build_git_sync_start_page() {
        var page = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        git_start_state_stack = new Gtk.Stack();
        git_start_state_stack.set_name("git-start-state-stack");
        git_start_state_stack.set_transition_type(Gtk.StackTransitionType.CROSSFADE);
        git_start_state_stack.add_named(build_git_sync_setup_page(), "setup");
        git_start_state_stack.add_named(build_git_sync_configured_page(), "configured");
        git_start_state_stack.set_visible_child_name("setup");
        page.append(git_start_state_stack);

        conflict_panel = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        conflict_panel.set_name("git-conflict-copies");
        conflict_panel.set_visible(false);
        var heading = new Gtk.Label("Local versions preserved as copies") { xalign = 0.0f };
        heading.add_css_class("heading");
        conflict_panel.append(heading);
        var scroll = new Gtk.ScrolledWindow();
        scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        scroll.set_max_content_height(180);
        scroll.set_propagate_natural_height(true);
        conflict_rows = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        scroll.set_child(conflict_rows);
        conflict_panel.append(scroll);
        page.append(conflict_panel);

        page.map.connect(start_conflict_refresh);
        page.unmap.connect(stop_conflict_refresh);
        return page;
    }

    internal void start_conflict_refresh() {
        conflict_refresh_timer = scheduler.schedule_repeating(30 * 1000, () => {
            refresh_visible_git_state.begin();
            return Source.CONTINUE;
        });
        refresh_visible_git_state.begin();
        keep_safe.refresh.begin();
    }

    internal void stop_conflict_refresh() {
        if (conflict_refresh_timer != 0) {
            scheduler.cancel(conflict_refresh_timer);
            conflict_refresh_timer = 0;
        }
    }

    internal void refresh_after_conflict_resolution() {
        refresh_git_configured_state.begin(null, false);
    }

    private async void refresh_visible_git_state() {
        if (api == null || current_project() == null || conflict_refresh_running) {
            return;
        }
        conflict_refresh_running = true;
        yield refresh_git_configured_state(null, false);
        conflict_refresh_running = false;
    }

    private void render_conflict_copies(Project? project) {
        var project_id = project?.project_id;
        var copies = project != null ? project.sync.conflict_copies : new Gee.ArrayList<GitConflictCopy>();
        if (conflict_project_id == project_id && shown_conflicts.size == copies.size) {
            bool unchanged = true;
            for (int i = 0; i < copies.size; i++) {
                if (!copies[i].matches(shown_conflicts[i])) {
                    unchanged = false;
                    break;
                }
            }
            if (unchanged) {
                return;
            }
        }
        conflict_project_id = project_id;
        shown_conflicts = copies;
        while (conflict_rows.get_first_child() != null) {
            conflict_rows.remove(conflict_rows.get_first_child());
        }
        conflict_panel.set_visible(copies.size > 0);
        if (project_id == null) {
            return;
        }
        foreach (var copy in copies) {
            var pair = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            var row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
            pair.append(row);
            row.append(conflict_card_button("Copy", copy.copy_title, project_id, copy.copy_id));
            if (copy.original_title != null && !copy.original_trashed) {
                row.append(conflict_card_button("Original", copy.original_title, project_id, copy.original_id));
                var compare = new Gtk.Button.with_label("Compare versions") { halign = Gtk.Align.START };
                compare.clicked.connect(() => compare_conflict_requested(project_id, copy.original_id, copy.copy_id));
                pair.append(compare);
            } else {
                var unavailable = new Gtk.Label(copy.original_trashed
                    ? "Original in Trash" : "Original unavailable") { xalign = 0.0f };
                unavailable.set_tooltip_text(copy.original_title ?? copy.original_id);
                unavailable.add_css_class("dim-label");
                row.append(unavailable);
            }
            conflict_rows.append(pair);
        }
    }

    private Gtk.Button conflict_card_button(string role, string title, string project_id, string card_id) {
        var text = "%s “%s”".printf(role, title);
        var button = new Gtk.Button.with_label(text) { hexpand = true };
        var label = (Gtk.Label) button.get_child();
        label.set_ellipsize(Pango.EllipsizeMode.END);
        label.set_xalign(0.0f);
        button.set_tooltip_text(text);
        button.clicked.connect(() => conflict_card_open_requested(project_id, card_id));
        return button;
    }

    private Gtk.Widget build_git_sync_setup_page() {
        var page = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);
        page.append(keep_safe.widget);
        more_ways_btn = new Gtk.ToggleButton.with_label("More ways to set this up") { halign = Gtk.Align.START };
        more_ways_btn.add_css_class("flat");
        page.append(more_ways_btn);
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);
        more_ways_btn.bind_property("active", box, "visible", BindingFlags.SYNC_CREATE);
        page.append(box);

        git_create_repository_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);
        var create_heading = new Gtk.Label("Create a repository") { xalign = 0.0f };
        create_heading.add_css_class("heading");
        git_create_repository_box.append(create_heading);
        box.append(git_create_repository_box);

        git_gh_cli_auto_btn = new Gtk.Button.with_label("Use GitHub CLI (Automatic)");
        git_gh_cli_auto_btn.set_halign(Gtk.Align.START);
        git_gh_cli_auto_btn.set_sensitive(false);
        git_gh_cli_auto_btn.clicked.connect(() => {
            run_github_cli_auto_sync.begin();
        });
        git_create_repository_box.append(git_gh_cli_auto_btn);

        git_gh_cli_status_label = new Gtk.Label("Checking GitHub CLI...") { xalign = 0.0f };
        git_gh_cli_status_label.set_wrap(true);
        git_gh_cli_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_gh_cli_status_label.add_css_class("dim-label");
        git_create_repository_box.append(git_gh_cli_status_label);

        var guided_btn = new Gtk.Button.with_label("Guided (I'm new to this)");
        guided_btn.set_halign(Gtk.Align.START);
        guided_btn.clicked.connect(() => {
            refresh_guided_github_username();
            git_sync_stack.set_visible_child_name("guided-part1");
        });
        git_create_repository_box.append(guided_btn);

        git_gh_cli_guided_btn = new Gtk.Button.with_label("Use GitHub CLI (auto-fill username)");
        git_gh_cli_guided_btn.set_halign(Gtk.Align.START);
        git_gh_cli_guided_btn.set_sensitive(false);
        git_gh_cli_guided_btn.clicked.connect(() => {
            if (git_gh_login.strip().length > 0 && git_guided_username_entry != null) {
                git_guided_username_entry.set_text(git_gh_login);
                persist_guided_github_username();
            }
            refresh_guided_github_username();
            git_sync_stack.set_visible_child_name("guided-part2");
            refresh_guided_ssh_email_default();
            check_guided_ssh_state.begin();
        });
        git_create_repository_box.append(git_gh_cli_guided_btn);

        var section = new Gtk.Label("Use an existing repository") { xalign = 0.0f };
        section.add_css_class("heading");
        section.set_margin_top(6);
        box.append(section);
        var join_hint = new Gtk.Label(
            "To join a shared project, choose Open Shared Project… in the ☰ menu and open the project file its " +
            "owner made in Sharing. Then enter the owner's repository URL. A local copy can also connect if it shares that repository's Git history."
        ) {
            xalign = 0.0f, wrap = true
        };
        join_hint.add_css_class("dim-label");
        box.append(join_hint);

        var provider_btn = new Gtk.Button.with_label("Provider setup (I know git)");
        provider_btn.set_halign(Gtk.Align.START);
        provider_btn.clicked.connect(() => {
            refresh_provider_setup_defaults();
            refresh_provider_setup_catalog.begin();
            git_sync_stack.set_visible_child_name("provider");
        });
        box.append(provider_btn);

        var remote_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var remote_label = new Gtk.Label("Remote URL:") { xalign = 0.0f };
        remote_label.set_size_request(110, -1);
        git_remote_entry = new Gtk.Entry();
        git_remote_entry.set_hexpand(true);
        git_remote_entry.set_placeholder_text("https://example.com/repo.git");
        var branch_label = new Gtk.Label("Push branch:") { xalign = 0.0f };
        branch_label.set_size_request(70, -1);
        git_branch_entry = new Gtk.Entry();
        git_branch_entry.set_width_chars(10);
        git_branch_entry.set_placeholder_text("local default");
        var save_btn = new Gtk.Button.with_label("Save");
        git_manual_save_btn = save_btn;
        save_btn.clicked.connect(() => {
            run_manual_remote_setup.begin();
        });
        remote_row.append(remote_label);
        remote_row.append(git_remote_entry);
        remote_row.append(branch_label);
        remote_row.append(git_branch_entry);
        remote_row.append(save_btn);
        box.append(remote_row);

        git_manual_status_label = new Gtk.Label("") { xalign = 0.0f };
        git_manual_status_label.set_wrap(true);
        git_manual_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_manual_status_label.add_css_class("dim-label");
        box.append(git_manual_status_label);

        git_setup_cancel_btn = new Gtk.Button.with_label("Cancel changes");
        git_setup_cancel_btn.set_halign(Gtk.Align.START);
        git_setup_cancel_btn.set_visible(false);
        git_setup_cancel_btn.clicked.connect(() => {
            project_state.editing_remote = false;
            render_git_project_state(displayed_git_project);
            refresh_git_configured_state.begin(null, false);
        });
        box.append(git_setup_cancel_btn);

        if (auto_check_github_cli) {
            check_github_cli_state.begin();
        }

        return page;
    }

    private Gtk.Widget build_git_sync_configured_page() {
        var page = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);

        var card = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        card.add_css_class("card");
        card.set_margin_top(4);
        card.set_margin_bottom(4);
        card.set_margin_start(4);
        card.set_margin_end(4);

        var title_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        title_row.set_margin_top(12);
        title_row.set_margin_start(12);
        title_row.set_margin_end(12);
        var configured_icon = new Gtk.Image.from_icon_name("emblem-ok-symbolic");
        configured_icon.set_name("git-configured-success-icon");
        configured_icon.add_css_class("success");
        configured_icon.set_tooltip_text("Git sync configured");
        title_row.append(configured_icon);
        var title = new Gtk.Label("Git sync configured") { xalign = 0.0f };
        title.add_css_class("title-4");
        title_row.append(title);
        card.append(title_row);

        what_is_safe_label = new Gtk.Label("") {
            xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, margin_start = 12, margin_end = 12
        };
        what_is_safe_label.set_name("git-what-is-safe");
        card.append(what_is_safe_label);
        save_recovery_btn = new Gtk.Button.with_label("Save a recovery file…") {
            halign = Gtk.Align.START, margin_start = 12, margin_end = 12
        };
        save_recovery_btn.clicked.connect(() => { save_recovery_file_requested(); });
        card.append(save_recovery_btn);

        git_configured_project_label = new Gtk.Label("") { xalign = 0.0f };
        git_configured_project_label.set_name("git-configured-project");
        git_configured_project_label.add_css_class("dim-label");
        git_configured_project_label.set_margin_start(12);
        git_configured_project_label.set_margin_end(12);
        card.append(git_configured_project_label);

        git_configured_repository_label = new Gtk.Label("") { xalign = 0.0f };
        git_configured_repository_label.set_name("git-configured-repository");
        git_configured_repository_label.add_css_class("heading");
        git_configured_repository_label.set_selectable(true);
        git_configured_repository_label.set_margin_start(12);
        git_configured_repository_label.set_margin_end(12);
        card.append(git_configured_repository_label);

        git_configured_remote_label = new Gtk.Label("") { xalign = 0.0f };
        git_configured_remote_label.set_name("git-configured-remote");
        git_configured_remote_label.set_selectable(true);
        git_configured_remote_label.set_ellipsize(Pango.EllipsizeMode.MIDDLE);
        git_configured_remote_label.add_css_class("dim-label");
        git_configured_remote_label.set_margin_start(12);
        git_configured_remote_label.set_margin_end(12);
        card.append(git_configured_remote_label);

        var status_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        status_row.set_margin_top(4);
        status_row.set_margin_start(12);
        status_row.set_margin_end(12);
        git_configured_status_label = new Gtk.Label("") { xalign = 0.0f };
        git_configured_status_label.set_name("git-configured-status");
        git_configured_status_label.add_css_class("heading");
        status_row.append(git_configured_status_label);
        card.append(status_row);

        git_configured_detail_label = new Gtk.Label("") { xalign = 0.0f };
        git_configured_detail_label.set_name("git-configured-detail");
        git_configured_detail_label.set_wrap(true);
        git_configured_detail_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_configured_detail_label.add_css_class("dim-label");
        git_configured_detail_label.set_margin_start(12);
        git_configured_detail_label.set_margin_end(12);
        card.append(git_configured_detail_label);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        actions.set_margin_top(6);
        actions.set_margin_bottom(12);
        actions.set_margin_start(12);
        actions.set_margin_end(12);

        git_configured_sync_btn = new Gtk.Button.with_label("Sync now");
        git_configured_sync_btn.add_css_class("suggested-action");
        git_configured_sync_btn.clicked.connect(() => sync_configured_project.begin());
        actions.append(git_configured_sync_btn);

        git_configured_open_btn = new Gtk.Button.with_label("Open repository");
        git_configured_open_btn.clicked.connect(open_configured_repository);
        actions.append(git_configured_open_btn);

        git_configured_copy_btn = new Gtk.Button.with_label("Copy URL");
        git_configured_copy_btn.clicked.connect(copy_configured_remote);
        actions.append(git_configured_copy_btn);

        git_configured_change_btn = new Gtk.Button.with_label("Change remote");
        git_configured_change_btn.clicked.connect(begin_change_remote);
        actions.append(git_configured_change_btn);

        git_configured_disconnect_btn = new Gtk.Button.with_label("Disconnect…");
        git_configured_disconnect_btn.add_css_class("destructive-action");
        git_configured_disconnect_btn.clicked.connect(confirm_disconnect_remote);
        actions.append(git_configured_disconnect_btn);
        card.append(actions);

        page.append(card);
        page.append(github_access.widget);
        page.append(card_titles.widget);
        var note = new Gtk.Label(
            "Holder will keep this project synced in the background. Disconnecting Holder does not delete the remote repository."
        ) { xalign = 0.0f };
        note.set_wrap(true);
        note.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        note.add_css_class("dim-label");
        page.append(note);
        return page;
    }

    private Project? current_project() {
        return project_selection != null
            ? project_selection.get_selected_item() as Project
            : null;
    }

    private async void refresh_git_configured_state(Project? optimistic_project = null,
                                                      bool render_initial = true,
                                                      bool finish_setup = false,
                                                      string? attempted_url = null) {
        var selected = current_project();
        var generation = project_state.begin_refresh();
        if (selected == null) {
            render_git_project_state(null);
            render_conflict_copies(null);
            return;
        }

        // Render the selection immediately, then replace it with the backend's current
        // immutable Project snapshot. This is especially important just after configuring
        // a remote, because the selection still contains the old git_remote_url.
        // A slow flow can finish after the selection moved to another project; its snapshot must not
        // be shown for the project that is selected now.
        var shown = optimistic_project != null && optimistic_project.project_id == selected.project_id
            ? optimistic_project
            : selected;
        if (render_initial) {
            render_git_project_state(shown);
        }
        if (conflict_project_id != shown.project_id) {
            render_conflict_copies(shown);
        }
        if (api == null) {
            return;
        }

        try {
            var projects = yield api.list_projects();
            if (!project_state.is_current(generation)) {
                return;
            }
            note_servers(projects);
            var current = current_project();
            if (current == null || current.project_id != selected.project_id) {
                return;
            }
            var refreshed = project_state.resolve_refreshed_project(projects, selected.project_id);
            if (refreshed != null) {
                if (finish_setup && (refreshed.git_remote_url ?? "").strip() != "" &&
                    (!project_state.editing_remote || refreshed.git_remote_url == attempted_url)) {
                    project_state.mark_connected();
                    git_sync_stack.set_visible_child_name("start");
                }
                render_git_project_state(refreshed);
                render_conflict_copies(refreshed);
                if (conflict_refresh_timer != 0) {
                    github_access.check.begin(); // only while this page is shown, as it asks GitHub
                }
            }
        } catch (Error e) {
            // Keep the last known durable state visible. Other API error surfaces provide
            // diagnostics; losing the configured card here would recreate the original UX bug.
        }
    }

    private async void finish_git_setup(IHolderApi active_api, Project project,
                                        string? saved_url = null, string? attempted_url = null) {
        if (api != active_api || current_project()?.project_id != project.project_id) {
            return;
        }

        Project? snapshot = null;
        if (saved_url != null) {
            project_state.mark_connected();
            git_sync_stack.set_visible_child_name("start");
            snapshot = GitSyncProjectState.project_snapshot_with_remote(project, saved_url);
        }
        yield refresh_git_configured_state(snapshot, snapshot != null, true, attempted_url);
    }

    private void render_git_project_state(Project? project) {
        if (git_start_state_stack == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the start page is built; nothing does that
        }
        displayed_git_project = project;
        github_access.set_project(project);
        card_titles.set_project(project);
        var page = project_state.select_page(project);
        git_create_repository_box.set_visible(!project_state.editing_remote);
        // Changing a remote is for someone who has one, so it goes straight to the address.
        keep_safe.widget.set_visible(!project_state.editing_remote);
        more_ways_btn.set_visible(!project_state.editing_remote);
        more_ways_btn.set_active(project_state.editing_remote || (more_ways_btn.get_active() && !leaving_edit));
        leaving_edit = project_state.editing_remote;
        keep_safe.set_project(project);
        if (page.show_setup) {
            git_start_state_stack.set_visible_child_name("setup");
            if (git_setup_cancel_btn != null) {
                git_setup_cancel_btn.set_visible(page.cancel_visible);
            }
            return;
        }

        var presentation = GitSyncPresenter.configured_state(
            project,
            new DateTime.now_utc().to_unix()
        );
        git_configured_web_url = presentation.web_url;
        git_configured_project_label.set_text("Project: %s".printf(project.label));
        git_configured_repository_label.set_text(presentation.repository_text);
        git_configured_remote_label.set_text(presentation.remote_url);
        git_configured_status_label.set_text(presentation.status_text);
        git_configured_status_label.remove_css_class("success");
        git_configured_status_label.remove_css_class("warning");
        git_configured_status_label.remove_css_class("error");
        git_configured_status_label.remove_css_class("accent");
        git_configured_status_label.add_css_class(presentation.status_class);
        git_configured_detail_label.set_text(presentation.detail_text);
        git_configured_open_btn.set_sensitive(git_configured_web_url.length > 0);
        var encrypted = ((!) project).privacy_mode == "encrypted_git";
        what_is_safe_label.set_text(KeepSafeText.what_is_safe(encrypted));
        save_recovery_btn.set_visible(encrypted);
        git_setup_cancel_btn.set_visible(false);
        git_start_state_stack.set_visible_child_name("configured");
    }

    // The project list shows which projects have a server, so it's told of any change.
    private void note_servers(Gee.ArrayList<Project> projects) {
        for (uint i = 0; project_selection != null && i < ((!) project_selection).get_n_items(); i++) {
            var listed = ((!) project_selection).get_item(i) as Project;
            var now = projects.first_match((project) => project.project_id == listed?.project_id);
            if (listed != null && now != null && ((!) listed).git_remote_url != ((!) now).git_remote_url) {
                ((!) listed).git_remote_url = ((!) now).git_remote_url;
            }
        }
    }

    // Projects were given a server somewhere else.
    public async void refresh_servers() {
        if (api == null) return;
        try {
            note_servers(yield ((!) api).list_projects());
        } catch (Error e) {
            return; // the next refresh tells the list
        }
        yield refresh_git_configured_state();
    }

    private async void finish_keeping_safe(Project project, bool pulled, string problem) {
        if (problem != "") {
            error_reported("%s has a server, but hasn't synced yet".printf(project.name), problem);
        } else {
            toast_requested("%s is on its server now.".printf(project.name));
        }
        if (pulled) {
            project_pulled(project.project_id);
            repository_history_changed(project.project_id);
        }
        if (api == null) return;
        try {
            // They may be looking at another project by now, and the list shows this one too.
            note_servers(yield ((!) api).list_projects());
        } catch (Error e) {
            // the next refresh tells the list
        }
        yield finish_git_setup((!) api, project);
    }

    private async void sync_configured_project() {
        var project = project_state.configured_project;
        if (project == null || api == null) {
            toast_requested("Select a configured project first.");
            return;
        }
        git_configured_sync_btn.set_sensitive(false);
        git_configured_status_label.set_text("Syncing…");
        try {
            var outcome = yield controller.sync_now_flow(api, project.project_id);
            if (outcome.error_title.length > 0) {
                error_reported(outcome.error_title, outcome.error_details);
            } else if (outcome.toast_message.length > 0) {
                toast_requested(outcome.toast_message);
            }
            if (outcome.pull_succeeded) {
                project_pulled(project.project_id);
                repository_history_changed(project.project_id);
            }
            yield refresh_git_configured_state(project);
        } catch (Error e) {
            git_configured_status_label.set_text("Needs attention");
            error_reported("Git sync failed", e.message);
        }
        git_configured_sync_btn.set_sensitive(true);
    }

    private void open_configured_repository() {
        if (git_configured_web_url.length == 0) {
            return;
        }
        try {
            uri_launcher.launch(git_configured_web_url);
        } catch (Error e) {
            error_reported("Could not open repository", e.message);
        }
    }

    private void copy_configured_remote() {
        var project = project_state.configured_project;
        if (project == null || project.git_remote_url == null) {
            return;
        }
        if (!clipboard.set_text(project.git_remote_url)) {
            error_reported("Clipboard unavailable", "No display available.");
            return;
        }
        toast_requested("Repository URL copied.");
    }

    private void begin_change_remote() {
        var project = project_state.configured_project;
        if (project == null || project.git_remote_url == null) {
            return;
        }
        project_state.editing_remote = true;
        git_remote_entry.set_text(project.git_remote_url);
        git_branch_entry.set_text("");
        git_manual_status_label.set_text(
            "Changing this updates Holder's remote; it does not delete the existing repository."
        );
        render_git_project_state(project);
        git_remote_entry.grab_focus();
    }

    private void confirm_disconnect_remote() {
        var project = project_state.configured_project;
        var root_window = widget.get_root() as Gtk.Window;
        if (project == null || root_window == null) {
            return;
        }
        var dialog = new Adw.AlertDialog(
            "Disconnect Git sync?",
            "Holder will stop syncing “%s”. Your cards and the remote repository will not be deleted.".printf(
                project.name
            )
        );
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("disconnect", "Disconnect");
        dialog.set_response_appearance("disconnect", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("cancel");
        dialog.set_close_response("cancel");
        dialog.response.connect((response) => {
            if (response == "disconnect") {
                disconnect_configured_remote.begin(project);
            }
        });
        dialog.present(root_window);
    }

    private async void disconnect_configured_remote(Project project) {
        if (api == null) {
            return;
        }
        git_configured_disconnect_btn.set_sensitive(false);
        try {
            yield api.set_project_git_remote(project.project_id, null);
            project_state.mark_disconnected(project.project_id);
            var selected = current_project();
            if (selected != null && selected.project_id == project.project_id) {
                git_configured_web_url = "";
                git_remote_entry.set_text("");
                git_branch_entry.set_text("");
                git_manual_status_label.set_text("Git sync disconnected. The remote repository was not deleted.");
                git_provider_status_label.set_text("");
                render_git_project_state(GitSyncProjectState.project_snapshot_with_remote(selected, null));
            } else {
                // Another project is selected now, so the page belongs to it: show its own state.
                refresh_git_configured_state.begin();
            }
            toast_requested("Git sync disconnected.");
        } catch (Error e) {
            error_reported("Could not disconnect Git sync", e.message);
        }
        git_configured_disconnect_btn.set_sensitive(true);
    }

    private async void run_manual_remote_setup() {
        var project = current_project();
        var remote_url = git_remote_entry != null ? git_remote_entry.get_text().strip() : "";
        var branch = git_branch_entry != null ? git_branch_entry.get_text().strip() : "";
        var validation = controller.validate_remote_setup_inputs(project, api, remote_url);
        if (!validation.ok) {
            if (validation.is_toast) {
                toast_requested(validation.message);
            } else {
                error_reported(validation.error_title, validation.error_details);
            }
            return;
        }
        yield apply_project_git_remote_and_sync(
            (Project) project,
            remote_url,
            branch,
            git_manual_status_label,
            git_manual_save_btn
        );
    }

    private async void apply_project_git_remote_and_sync(Project selected_project,
                                                         string remote_url,
                                                         string branch,
                                                         Gtk.Label? status_label,
                                                         Gtk.Button? action_button) {
        var active_api = api;
        if (active_api == null) return;
        action_button?.set_sensitive(false);
        try {
            Project saved_project;
            string? confirmed_url = null;
            while (true) {
                saved_project = yield GitSyncService.read_setup_project(active_api, selected_project.project_id);
                if (api != active_api || current_project()?.project_id != selected_project.project_id) {
                    return;
                }
                var saved_url = (saved_project.git_remote_url ?? "").strip();
                if (saved_url == "" || saved_url == remote_url || saved_url == confirmed_url) {
                    break;
                }

                var dialog = new Adw.AlertDialog(
                    "Change repository?",
                    "Current repository: %s\nNew repository: %s".printf(saved_url, remote_url)
                );
                dialog.add_response("cancel", "Cancel");
                dialog.add_response("change", "Change repository");
                dialog.set_default_response("cancel");
                dialog.set_close_response("cancel");
                if ((yield dialog.choose(widget, null)) != "change" ||
                    api != active_api || current_project()?.project_id != selected_project.project_id) {
                    return;
                }
                confirmed_url = saved_url;
            }

            status_label?.set_text("Connecting to repository...");
            var result = yield controller.apply_project_git_remote_and_sync(
                active_api,
                GitSyncProjectState.project_snapshot_with_remote(selected_project, saved_project.git_remote_url),
                remote_url,
                branch
            );
            status_label?.set_text(result.summary_text);
            report_setup_sync_outcome(selected_project.project_id, result.sync_outcome);
            if (result.toast_message.strip().length > 0) {
                toast_requested(result.toast_message);
            }
            if (result.remote_saved) {
                yield finish_git_setup(active_api, selected_project, remote_url);
            } else if (api == active_api && current_project()?.project_id == selected_project.project_id) {
                yield refresh_git_configured_state(null, false);
            }
        } catch (Error e) {
            status_label?.set_text("Git sync failed: %s".printf(e.message));
            error_reported("Git sync failed", e.message);
            yield finish_git_setup(active_api, selected_project,
                (e is GitRemoteSetupError.REMOTE_SAVED) ? remote_url : null, remote_url);
        } finally {
            action_button?.set_sensitive(true);
        }
    }

    private void report_setup_sync_outcome(string project_id, GitSyncNowOutcome? outcome) {
        if (outcome == null) {
            return;
        }
        if (outcome.error_title != "") {
            error_reported(outcome.error_title, outcome.error_details);
        }
        if (outcome.pull_succeeded) {
            project_pulled(project_id);
            repository_history_changed(project_id);
        }
    }

    private Gtk.Widget build_git_sync_guided_part1_page() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);

        var part_title = new Gtk.Label("Part 1/4: Username") { xalign = 0.0f };
        part_title.add_css_class("title-5");
        box.append(part_title);

        var body = new Gtk.Label(
            "There are many remote Git providers. In this guided setup, we'll use GitHub, the most widely used Git hosting platform.\n" +
            "If you prefer another provider, you can use the provider setup instead.\n\n" +
            "First thing you need is a GitHub username."
        ) { xalign = 0.0f };
        body.set_wrap(true);
        body.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        body.add_css_class("dim-label");
        box.append(body);

        var signup = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var signup_prefix = new Gtk.Label("If you don't have one:") { xalign = 0.0f };
        signup_prefix.add_css_class("dim-label");
        var signup_link = new Gtk.LinkButton.with_label("https://github.com/signup",
                                                         "click here to go to your browser to make one");
        signup_link.set_halign(Gtk.Align.START);
        signup.append(signup_prefix);
        signup.append(signup_link);
        box.append(signup);

        var username_label = new Gtk.Label("GitHub username") { xalign = 0.0f };
        box.append(username_label);
        git_guided_username_entry = new Gtk.Entry();
        git_guided_username_entry.set_placeholder_text("your-github-username");
        git_guided_username_entry.changed.connect(() => {
            refresh_guided_next_button_state();
        });
        box.append(git_guided_username_entry);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var back_btn = new Gtk.Button.with_label("Back");
        back_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("start");
        });
        git_guided_next_btn = new Gtk.Button.with_label("Next");
        git_guided_next_btn.set_sensitive(false);
        git_guided_next_btn.clicked.connect(() => {
            persist_guided_github_username();
            git_sync_stack.set_visible_child_name("guided-part2");
            refresh_guided_ssh_email_default();
            check_guided_ssh_state.begin();
        });
        actions.append(back_btn);
        actions.append(git_guided_next_btn);
        box.append(actions);

        refresh_guided_github_username();
        refresh_guided_next_button_state();
        return box;
    }

    private void refresh_guided_github_username() {
        if (git_guided_username_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the guided page is built; nothing does that
        }
        git_guided_username_entry.set_text(
            GitSyncGuided.prefill_username(git_gh_login, controller.get_saved_github_username())
        );
        refresh_guided_next_button_state();
    }

    private void refresh_git_cli_controls() {
        var presentation = GitSyncPresenter.git_cli_controls(
            git_gh_available,
            git_gh_authenticated,
            git_gh_login
        );
        if (git_guided_repo_mode_label != null) {
            git_guided_repo_mode_label.set_text(presentation.repo_mode_text);
        }
        if (git_guided_repo_manual_label != null) {
            git_guided_repo_manual_label.set_text(presentation.repo_manual_label);
        }
        if (git_guided_repo_manual_instructions_label != null) {
            git_guided_repo_manual_instructions_label.set_markup(
                presentation.repo_manual_instructions_markup
            );
        }

        if (git_gh_cli_status_label != null) {
            git_gh_cli_status_label.set_text(presentation.cli_status_text);
        }
        if (git_gh_cli_auto_btn != null) {
            git_gh_cli_auto_btn.set_visible(presentation.cli_buttons_visible);
            git_gh_cli_auto_btn.set_sensitive(presentation.cli_buttons_sensitive);
        }
        if (git_gh_cli_guided_btn != null) {
            git_gh_cli_guided_btn.set_visible(presentation.cli_buttons_visible);
            git_gh_cli_guided_btn.set_sensitive(presentation.cli_buttons_sensitive);
        }
        if (git_guided_create_repo_cli_btn != null) {
            git_guided_create_repo_cli_btn.set_visible(presentation.cli_buttons_sensitive);
            git_guided_create_repo_cli_btn.set_sensitive(presentation.cli_buttons_sensitive);
        }
    }

    private async void check_github_cli_state() {
        var serial = ++cli_check_serial;
        var state = yield controller.detect_github_cli_state();
        if (serial != cli_check_serial) {
            // A newer check was started while this one ran; its result is the current one.
            return;
        }
        git_gh_available = state.available;
        git_gh_authenticated = state.authenticated;
        git_gh_login = state.login;
        if (git_gh_login.length > 0) {
            controller.set_saved_github_username(git_gh_login);
            if (git_guided_username_entry != null) {
                git_guided_username_entry.set_text(git_gh_login);
                refresh_guided_next_button_state();
            }
        }
        refresh_git_cli_controls();
    }

    private async void create_guided_repository_with_cli() {
        var username = guided_github_username();
        var repo_name = git_guided_repo_name_entry != null ? git_guided_repo_name_entry.get_text().strip() : "";
        var check = GitSyncValidation.cli_repo_inputs(username, repo_name);
        if (!check.ok) {
            toast_requested(check.toast_message);
            return;
        }
        if (git_guided_create_repo_cli_btn != null) {
            git_guided_create_repo_cli_btn.set_sensitive(false);
        }
        if (git_guided_repo_next_btn != null) {
            git_guided_repo_next_btn.set_sensitive(false);
        }
        if (git_guided_repo_status_label != null) {
            git_guided_repo_status_label.set_text("Creating private repository via GitHub CLI...");
        }

        var active_api = api;
        var project = current_project();
        try {
            if (project != null) {
                if (active_api == null) {
                    throw new IOError.NOT_CONNECTED("Backend API client is not ready.");
                }
                yield GitSyncService.require_unconfigured_project(active_api, project.project_id);
                if (api != active_api || current_project()?.project_id != project.project_id) {
                    return;
                }
            }
            var create_result = yield controller.create_guided_repository_flow(username, repo_name);
            git_guided_repo_status_label?.set_text(create_result.status_text);
            if (create_result.exists) {
                if (current_project()?.project_id == project?.project_id) {
                    remember_guided_part4_target(username, repo_name);
                    git_guided_push_intro_label?.set_text(create_result.push_intro_text);
                    git_guided_push_status_label?.set_text("");
                    advance_guided_repository_page();
                }
            } else {
                error_reported(create_result.error_title, create_result.error_details);
            }
        } catch (Error e) {
            git_guided_repo_status_label?.set_text(e.message);
            error_reported("GitHub CLI repository creation failed", e.message);
            if (project != null && active_api != null) {
                yield finish_git_setup(active_api, project);
            }
        } finally {
            git_guided_create_repo_cli_btn?.set_sensitive(true);
            git_guided_repo_next_btn?.set_sensitive(true);
        }
    }

    private async void run_github_cli_auto_sync() {
        if (project_state.editing_remote) return;
        var active_api = api;
        var selected_project = current_project();
        var validation = GitSyncValidation.auto_sync_inputs(
            selected_project,
            api != null,
            git_gh_authenticated,
            git_gh_login
        );
        if (!validation.ok) {
            if (validation.is_toast) {
                toast_requested(validation.message);
            } else {
                error_reported(validation.error_title, validation.error_details);
            }
            return;
        }

        var username = git_gh_login.strip();
        var repo_name = controller.normalize_repository_name(selected_project.name ?? "");
        var remote_url = GitSyncGuided.github_ssh_remote(username, repo_name);

        if (git_gh_cli_auto_btn != null) {
            git_gh_cli_auto_btn.set_sensitive(false);
        }
        if (git_gh_cli_guided_btn != null) {
            git_gh_cli_guided_btn.set_sensitive(false);
        }
        if (git_gh_cli_status_label != null) {
            git_gh_cli_status_label.set_text(GitSyncGuided.auto_sync_progress(username, repo_name));
        }

        // Kept until after refresh_git_cli_controls(), which would otherwise overwrite the label.
        string? failure_status = null;
        try {
            var flow_result = yield controller.run_github_cli_auto_sync_flow(
                active_api,
                selected_project,
                username
            );
            if (git_gh_cli_status_label != null) {
                git_gh_cli_status_label.set_text(flow_result.status_text);
            }
            if (flow_result.error_title.strip().length > 0) {
                error_reported(flow_result.error_title, flow_result.error_details);
            } else if (flow_result.toast_message.strip().length > 0) {
                toast_requested(flow_result.toast_message);
            }
            report_setup_sync_outcome(selected_project.project_id, flow_result.sync_outcome);
            if (flow_result.remote_saved) {
                if (flow_result.sync_outcome == null) {
                    repository_history_changed(selected_project.project_id);
                }
                refresh_git_cli_controls();
                yield finish_git_setup(active_api, selected_project, remote_url);
                return;
            }
            failure_status = flow_result.status_text;
        } catch (Error e) {
            failure_status = "GitHub CLI setup failed: %s".printf(e.message);
            error_reported("Git sync failed", e.message);
            yield finish_git_setup(active_api, selected_project,
                (e is GitRemoteSetupError.REMOTE_SAVED) ? remote_url : null);
        }
        refresh_git_cli_controls();
        if (failure_status != null && git_gh_cli_status_label != null) {
            git_gh_cli_status_label.set_text(failure_status);
        }
    }

    private Gtk.Widget build_git_sync_guided_part2_page() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);

        var part_title = new Gtk.Label("Part 2/4: SSH Key") { xalign = 0.0f };
        part_title.add_css_class("title-5");
        box.append(part_title);

        var body = new Gtk.Label(
            "We'll set up SSH so Holder can sync your project with GitHub."
        ) { xalign = 0.0f };
        body.set_wrap(true);
        body.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        body.add_css_class("dim-label");
        box.append(body);

        git_guided_ssh_status_label = new Gtk.Label("Checking SSH setup...") { xalign = 0.0f };
        git_guided_ssh_status_label.set_wrap(true);
        git_guided_ssh_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        box.append(git_guided_ssh_status_label);

        git_guided_missing_key_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        var email_label = new Gtk.Label("Email address for your SSH key") { xalign = 0.0f };
        git_guided_email_entry = new Gtk.Entry();
        git_guided_email_entry.set_placeholder_text("you@example.com");
        git_guided_generate_key_btn = new Gtk.Button.with_label("Generate SSH Key");
        git_guided_generate_key_btn.set_halign(Gtk.Align.START);
        git_guided_generate_key_btn.clicked.connect(() => {
            generate_guided_ssh_key.begin();
        });
        git_guided_missing_key_box.append(email_label);
        git_guided_missing_key_box.append(git_guided_email_entry);
        git_guided_missing_key_box.append(git_guided_generate_key_btn);
        box.append(git_guided_missing_key_box);

        git_guided_key_ready_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        var key_label = new Gtk.Label("Public key (copy and paste into GitHub)") { xalign = 0.0f };
        git_guided_pubkey_view = new Gtk.TextView();
        git_guided_pubkey_view.set_editable(false);
        git_guided_pubkey_view.set_cursor_visible(false);
        git_guided_pubkey_view.set_wrap_mode(Gtk.WrapMode.CHAR);
        WindowsMonospace.apply(git_guided_pubkey_view);
        var key_scroll = new Gtk.ScrolledWindow();
        key_scroll.set_min_content_height(80);
        key_scroll.set_child(git_guided_pubkey_view);
        git_guided_copy_key_btn = new Gtk.Button.with_label("Copy Public Key");
        git_guided_copy_key_btn.set_halign(Gtk.Align.START);
        git_guided_copy_key_btn.clicked.connect(() => {
            copy_guided_public_key();
        });
        git_guided_key_ready_box.append(key_label);
        git_guided_key_ready_box.append(key_scroll);
        git_guided_key_ready_box.append(git_guided_copy_key_btn);
        box.append(git_guided_key_ready_box);

        git_guided_open_keys_btn = new Gtk.Button.with_label("Open GitHub SSH Keys Page");
        git_guided_open_keys_btn.set_halign(Gtk.Align.START);
        git_guided_open_keys_btn.clicked.connect(() => {
            open_guided_github_ssh_keys_page();
        });
        box.append(git_guided_open_keys_btn);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var back_btn = new Gtk.Button.with_label("Back");
        back_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("guided-part1");
        });
        var recheck_btn = new Gtk.Button.with_label("Re-check");
        recheck_btn.clicked.connect(() => {
            check_guided_ssh_state.begin();
        });
        var next_btn = new Gtk.Button.with_label("Next");
        next_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("guided-part3");
            refresh_guided_repo_name_default();
        });
        actions.append(back_btn);
        actions.append(recheck_btn);
        actions.append(next_btn);
        box.append(actions);

        set_guided_key_ui_visibility(false);
        return box;
    }

    private Gtk.Widget build_git_sync_guided_part3_page() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);

        var part_title = new Gtk.Label("Part 3/4: Repository") { xalign = 0.0f };
        part_title.add_css_class("title-5");
        box.append(part_title);

        git_guided_repo_mode_label = new Gtk.Label("") { xalign = 0.0f };
        git_guided_repo_mode_label.set_wrap(true);
        git_guided_repo_mode_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_guided_repo_mode_label.add_css_class("dim-label");
        box.append(git_guided_repo_mode_label);

        var create_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        git_guided_repo_manual_label = new Gtk.Label("Create a new repository:") { xalign = 0.0f };
        git_guided_repo_manual_label.add_css_class("dim-label");
        git_guided_repo_create_link = new Gtk.LinkButton.with_label("https://github.com/new", "https://github.com/new");
        git_guided_repo_create_link.set_halign(Gtk.Align.START);
        create_row.append(git_guided_repo_manual_label);
        create_row.append(git_guided_repo_create_link);
        box.append(create_row);

        git_guided_repo_manual_instructions_label = new Gtk.Label(
            "Fill in the repository name, and you need to tell us the same name below.\n\n" +
            "You can leave the description blank.\n\n" +
            "<b>Under 2. Configuration\n" +
            "there is \"Choose visibility *\"\n" +
            "Change the drop down to 🔒Private</b>\n\n" +
            "We want the external repository to be empty, so leave the next three options alone.\n\n" +
            "So under \"Add README\", leave it \"Off\"\n" +
            "Under \"Add .gitignore\", leave it at \"No .gitignore\"\n" +
            "Under \"Add license\", leave it at \"No licence\"\n\n" +
            "Click the green button called \"Create repository\""
        ) { xalign = 0.0f };
        git_guided_repo_manual_instructions_label.set_use_markup(true);
        git_guided_repo_manual_instructions_label.set_wrap(true);
        git_guided_repo_manual_instructions_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_guided_repo_manual_instructions_label.add_css_class("dim-label");
        box.append(git_guided_repo_manual_instructions_label);

        var repo_label = new Gtk.Label("The repository name:") { xalign = 0.0f };
        box.append(repo_label);
        git_guided_repo_name_entry = new Gtk.Entry();
        git_guided_repo_name_entry.set_hexpand(true);
        git_guided_repo_name_entry.changed.connect(() => {
            if (git_guided_repo_status_label != null) {
                git_guided_repo_status_label.set_text("");
            }
        });
        box.append(git_guided_repo_name_entry);

        git_guided_repo_status_label = new Gtk.Label("") { xalign = 0.0f };
        git_guided_repo_status_label.set_wrap(true);
        git_guided_repo_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_guided_repo_status_label.add_css_class("dim-label");
        box.append(git_guided_repo_status_label);

        git_guided_create_repo_cli_btn = new Gtk.Button.with_label("Create Private Repo with GitHub CLI");
        git_guided_create_repo_cli_btn.set_halign(Gtk.Align.START);
        git_guided_create_repo_cli_btn.set_visible(false);
        git_guided_create_repo_cli_btn.clicked.connect(() => {
            create_guided_repository_with_cli.begin();
        });
        box.append(git_guided_create_repo_cli_btn);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var back_btn = new Gtk.Button.with_label("Back");
        back_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("guided-part2");
        });
        git_guided_repo_next_btn = new Gtk.Button.with_label("Next");
        git_guided_repo_next_btn.clicked.connect(() => {
            verify_guided_repository_exists.begin();
        });
        actions.append(back_btn);
        actions.append(git_guided_repo_next_btn);
        box.append(actions);

        refresh_guided_repo_name_default();
        refresh_git_cli_controls();
        return box;
    }

    private Gtk.Widget build_git_sync_guided_part4_page() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);

        var part_title = new Gtk.Label("Part 4/4: Push Cards") { xalign = 0.0f };
        part_title.add_css_class("title-5");
        box.append(part_title);

        git_guided_push_intro_label = new Gtk.Label("") { xalign = 0.0f };
        git_guided_push_intro_label.set_wrap(true);
        git_guided_push_intro_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_guided_push_intro_label.add_css_class("dim-label");
        box.append(git_guided_push_intro_label);

        git_guided_push_status_label = new Gtk.Label("") { xalign = 0.0f };
        git_guided_push_status_label.set_wrap(true);
        git_guided_push_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_guided_push_status_label.add_css_class("dim-label");
        box.append(git_guided_push_status_label);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var back_btn = new Gtk.Button.with_label("Back");
        back_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("guided-part3");
        });
        git_guided_push_btn = new Gtk.Button.with_label("Push Cards");
        git_guided_push_btn.clicked.connect(() => {
            var check = GitSyncValidation.push_inputs(
                git_guided_part4_username,
                git_guided_part4_repo_name
            );
            if (!check.ok) {
                toast_requested(check.toast_message);
                git_sync_stack.set_visible_child_name("guided-part3");
                return;
            }
            run_guided_part4_setup.begin(git_guided_part4_username, git_guided_part4_repo_name);
        });
        actions.append(back_btn);
        actions.append(git_guided_push_btn);
        box.append(actions);
        return box;
    }

    private Gtk.Widget build_git_sync_provider_page() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);

        var part_title = new Gtk.Label("Provider setup") { xalign = 0.0f };
        part_title.add_css_class("title-5");
        box.append(part_title);

        var intro = new Gtk.Label(
            "Choose a provider and transport, then set namespace and repository. " +
            "Holder will generate a remote URL that you can edit before saving."
        ) { xalign = 0.0f };
        intro.set_wrap(true);
        intro.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        intro.add_css_class("dim-label");
        box.append(intro);

        var provider_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var provider_label = new Gtk.Label("Provider:") { xalign = 0.0f };
        provider_label.set_size_request(130, -1);
        git_provider_name_model = new Gtk.StringList(null);
        git_provider_dropdown = new Gtk.DropDown(git_provider_name_model, null);
        git_provider_dropdown.set_hexpand(true);
        git_provider_dropdown.notify["selected"].connect(() => {
            refresh_provider_transport_options();
            update_provider_remote_preview();
        });
        provider_row.append(provider_label);
        provider_row.append(git_provider_dropdown);
        box.append(provider_row);

        var transport_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var transport_label = new Gtk.Label("Transport:") { xalign = 0.0f };
        transport_label.set_size_request(130, -1);
        git_provider_transport_dropdown = new Gtk.DropDown(new Gtk.StringList(null), null);
        git_provider_transport_dropdown.notify["selected"].connect(() => {
            update_provider_remote_preview();
        });
        transport_row.append(transport_label);
        transport_row.append(git_provider_transport_dropdown);
        box.append(transport_row);

        var namespace_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var namespace_label = new Gtk.Label("Account/Namespace:") { xalign = 0.0f };
        namespace_label.set_size_request(130, -1);
        git_provider_namespace_entry = new Gtk.Entry();
        git_provider_namespace_entry.set_hexpand(true);
        git_provider_namespace_entry.changed.connect(() => {
            update_provider_remote_preview();
        });
        namespace_row.append(namespace_label);
        namespace_row.append(git_provider_namespace_entry);
        box.append(namespace_row);

        var repo_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var repo_label = new Gtk.Label("Repository:") { xalign = 0.0f };
        repo_label.set_size_request(130, -1);
        git_provider_repo_entry = new Gtk.Entry();
        git_provider_repo_entry.set_hexpand(true);
        git_provider_repo_entry.changed.connect(() => {
            update_provider_remote_preview();
        });
        repo_row.append(repo_label);
        repo_row.append(git_provider_repo_entry);
        box.append(repo_row);

        var host_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        git_provider_host_row = host_row;
        var host_label = new Gtk.Label("Host (if needed):") { xalign = 0.0f };
        host_label.set_size_request(130, -1);
        git_provider_host_entry = new Gtk.Entry();
        git_provider_host_entry.set_placeholder_text("git.example.com");
        git_provider_host_entry.set_hexpand(true);
        git_provider_host_entry.changed.connect(() => {
            update_provider_remote_preview();
        });
        host_row.append(host_label);
        host_row.append(git_provider_host_entry);
        box.append(host_row);

        var preview_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var preview_label = new Gtk.Label("Remote URL:") { xalign = 0.0f };
        preview_label.set_size_request(130, -1);
        git_provider_remote_entry = new Gtk.Entry();
        git_provider_remote_entry.set_hexpand(true);
        preview_row.append(preview_label);
        preview_row.append(git_provider_remote_entry);
        box.append(preview_row);

        git_provider_template_label = new Gtk.Label("") { xalign = 0.0f };
        git_provider_template_label.set_wrap(true);
        git_provider_template_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_provider_template_label.add_css_class("dim-label");
        box.append(git_provider_template_label);

        var branch_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var branch_label = new Gtk.Label("Push branch:") { xalign = 0.0f };
        branch_label.set_size_request(130, -1);
        git_provider_branch_entry = new Gtk.Entry();
        git_provider_branch_entry.set_placeholder_text("local default");
        branch_row.append(branch_label);
        branch_row.append(git_provider_branch_entry);
        box.append(branch_row);

        git_provider_status_label = new Gtk.Label("") { xalign = 0.0f };
        git_provider_status_label.set_wrap(true);
        git_provider_status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        git_provider_status_label.add_css_class("dim-label");
        box.append(git_provider_status_label);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var back_btn = new Gtk.Button.with_label("Back");
        back_btn.clicked.connect(() => {
            git_sync_stack.set_visible_child_name("start");
        });
        git_provider_apply_btn = new Gtk.Button.with_label("Connect and sync");
        git_provider_apply_btn.clicked.connect(() => {
            run_provider_remote_setup.begin();
        });
        actions.append(back_btn);
        actions.append(git_provider_apply_btn);
        box.append(actions);

        refresh_provider_setup_defaults();
        return box;
    }

    private void refresh_guided_ssh_email_default() {
        if (git_guided_email_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the SSH page is built; nothing does that
        }
        if (git_guided_email_entry.get_text().strip().length > 0) {
            return;
        }
        var email = GitSyncGuided.noreply_email(
            git_guided_username_entry != null ? git_guided_username_entry.get_text() : ""
        );
        if (email.length > 0) {
            git_guided_email_entry.set_text(email);
        }
    }

    private void refresh_provider_setup_defaults() {
        if (git_provider_repo_entry != null) {
            var project = current_project();
            var name = project != null ? project.name : "";
            git_provider_repo_entry.set_text(controller.normalize_repository_name(name));
        }
        if (git_provider_namespace_entry != null) {
            var namespace_default = GitSyncGuided.provider_namespace_default(
                git_provider_namespace_entry.get_text(),
                guided_github_username()
            );
            if (namespace_default != null) {
                git_provider_namespace_entry.set_text(namespace_default);
            }
        }
        update_provider_remote_preview();
    }

    private async void refresh_provider_setup_catalog() {
        if (api == null) {
            return;
        }
        try {
            var providers = yield api.list_git_provider_catalog();
            git_provider_entries.clear();
            if (git_provider_name_model != null) {
                git_provider_name_model.splice(0, git_provider_name_model.get_n_items(), null);
            }
            foreach (var provider in providers) {
                git_provider_entries.add(provider);
                if (git_provider_name_model != null) {
                    git_provider_name_model.append(GitProviderOptions.provider_label(provider));
                }
            }
            if (git_provider_dropdown != null && providers.size > 0) {
                git_provider_dropdown.set_selected(0);
            }
            refresh_provider_transport_options();
            update_provider_remote_preview();
        } catch (Error e) {
            if (git_provider_status_label != null) {
                git_provider_status_label.set_text("Provider catalog load failed: %s".printf(e.message));
            }
            error_reported("Git provider catalog refresh failed", e.message);
        }
    }

    private GitProviderCatalogEntry? selected_git_provider_entry() {
        if (git_provider_dropdown == null) {
            return null; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the provider page is built; nothing does that
        }
        return GitProviderOptions.entry_at(git_provider_entries, git_provider_dropdown.get_selected());
    }

    private void refresh_provider_transport_options() {
        if (git_provider_transport_dropdown == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the transport row is built; nothing does that
        }
        var choices = GitProviderOptions.transport_options(selected_git_provider_entry());
        git_provider_transport_choices = choices.options;

        var model = new Gtk.StringList(null);
        foreach (var item in choices.options) {
            model.append(item);
        }
        git_provider_transport_dropdown.set_model(model);
        git_provider_transport_dropdown.set_selected(choices.selected_index);
    }

    private string selected_provider_transport() {
        if (git_provider_transport_dropdown == null) {
            return "ssh"; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the transport row is built; nothing does that
        }
        return GitProviderOptions.resolve_transport(
            git_provider_transport_choices,
            git_provider_transport_dropdown.get_selected()
        );
    }

    private void update_provider_remote_preview() {
        if (git_provider_remote_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the provider page is built; nothing does that
        }
        var provider = selected_git_provider_entry();
        if (provider == null) {
            git_provider_remote_entry.set_text("");
            if (git_provider_template_label != null) {
                git_provider_template_label.set_text("No provider selected.");
            }
            return;
        }

        // The remote entry checked above is built after these entries, so they all exist.
        var namespace_value = git_provider_namespace_entry.get_text().strip();
        var repo_value = git_provider_repo_entry.get_text().strip();
        var host_value = git_provider_host_entry.get_text().strip();
        var preview = GitSyncPresenter.provider_remote_preview(
            provider,
            selected_provider_transport(),
            namespace_value,
            repo_value,
            host_value
        );
        if (git_provider_host_row != null) {
            git_provider_host_row.set_visible(preview.needs_host);
            if (preview.clear_host) {
                git_provider_host_entry.set_text("");
            }
        }
        git_provider_remote_entry.set_text(preview.remote_url);
        if (git_provider_template_label != null) {
            git_provider_template_label.set_text(preview.template_label);
        }
    }

    private async void run_provider_remote_setup() {
        var selected_project = current_project();
        var remote_url = git_provider_remote_entry != null ? git_provider_remote_entry.get_text().strip() : "";
        var branch = git_provider_branch_entry != null ? git_provider_branch_entry.get_text().strip() : "";
        var validation = controller.validate_remote_setup_inputs(selected_project, api, remote_url);
        if (!validation.ok) {
            if (validation.is_toast) {
                toast_requested(validation.message);
            } else {
                error_reported(validation.error_title, validation.error_details);
            }
            return;
        }
        yield apply_project_git_remote_and_sync(
            (Project) selected_project,
            remote_url,
            branch,
            git_provider_status_label,
            git_provider_apply_btn
        );
    }

    private void refresh_guided_repo_name_default() {
        if (git_guided_repo_name_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the repository page is built; nothing does that
        }
        git_guided_repo_name_entry.set_text(GitSyncGuided.default_repo_name(current_project()));
    }

    private string guided_github_username() {
        return GitSyncGuided.resolve_username(
            git_guided_username_entry != null ? git_guided_username_entry.get_text() : "",
            controller.get_saved_github_username()
        );
    }

    private async void verify_guided_repository_exists() {
        var username = guided_github_username();
        var repo_name = git_guided_repo_name_entry != null ? git_guided_repo_name_entry.get_text().strip() : "";
        var check = GitSyncValidation.verify_repo_inputs(username, repo_name);
        if (!check.ok) {
            toast_requested(check.toast_message);
            if (check.retreat == GuidedRetreat.USERNAME_PAGE) {
                git_sync_stack.set_visible_child_name("guided-part1");
            }
            return;
        }

        if (git_guided_repo_next_btn != null) {
            git_guided_repo_next_btn.set_sensitive(false);
        }
        git_guided_repo_status_label.set_text("Checking whether repository exists on GitHub...");

        var verify_result = yield controller.verify_github_repository_exists_flow(username, repo_name);

        if (git_guided_repo_next_btn != null) {
            git_guided_repo_next_btn.set_sensitive(true);
        }

        if (verify_result.exists) {
            git_guided_repo_status_label.set_text(verify_result.status_text);
            remember_guided_part4_target(username, repo_name);
            if (git_guided_push_intro_label != null) {
                git_guided_push_intro_label.set_text(verify_result.push_intro_text);
            }
            if (git_guided_push_status_label != null) {
                git_guided_push_status_label.set_text("");
            }
            advance_guided_repository_page();
            return;
        }

        git_guided_repo_status_label.set_text(verify_result.status_text);
        error_reported(verify_result.error_title, verify_result.error_details);
    }

    // The repository that part 4 pushes to, and the project it was set up for (empty when none was
    // selected yet, in which case any project may be pushed).
    private void remember_guided_part4_target(string username, string repo_name) {
        git_guided_part4_username = username;
        git_guided_part4_repo_name = repo_name;
        var project = current_project();
        git_guided_part4_project_id = project != null ? project.project_id : "";
    }

    // A slow check can finish after the user went back or left the guided flow; only move on if they
    // are still waiting on the repository page.
    private void advance_guided_repository_page() {
        if (git_sync_stack.get_visible_child_name() == "guided-part3") {
            git_sync_stack.set_visible_child_name("guided-part4");
        }
    }

    private async void run_guided_part4_setup(string username, string repo_name) {
        if (project_state.editing_remote) return;
        var active_api = api;
        var selected_project = current_project();
        var validation = GitSyncValidation.project_and_api(selected_project, api != null);
        if (!validation.ok) {
            if (validation.is_toast) {
                toast_requested(validation.message);
            } else {
                error_reported(validation.error_title, validation.error_details);
            }
            return;
        }
        if (git_guided_part4_project_id.length > 0 &&
            selected_project.project_id != git_guided_part4_project_id) {
            // The selection moved to another project since this repository was set up; pushing it
            // there would put the wrong project's cards into the repository.
            toast_requested("The selected project changed. Set up the repository again for this project.");
            git_sync_stack.set_visible_child_name("guided-part3");
            return;
        }

        if (git_guided_push_btn != null) {
            git_guided_push_btn.set_sensitive(false);
        }
        if (git_guided_push_status_label != null) {
            git_guided_push_status_label.set_text("Connecting to repository...");
        }

        var remote_url = GitSyncGuided.github_ssh_remote(username, repo_name);
        try {
            var result = yield controller.run_github_guided_sync_flow(
                active_api,
                selected_project,
                username,
                repo_name
            );
            if (git_guided_push_status_label != null) {
                git_guided_push_status_label.set_text(result.status_text);
            }
            if (result.toast_message.strip().length > 0) {
                toast_requested(result.toast_message);
            }
            report_setup_sync_outcome(selected_project.project_id, result.sync_outcome);
            if (result.remote_saved) {
                if (result.sync_outcome == null) {
                    repository_history_changed(selected_project.project_id);
                }
                yield finish_git_setup(active_api, selected_project, remote_url);
            }
        } catch (Error e) {
            git_guided_push_status_label?.set_text("Git sync failed: %s".printf(e.message));
            error_reported("Git sync failed", e.message);
            yield finish_git_setup(active_api, selected_project,
                (e is GitRemoteSetupError.REMOTE_SAVED) ? remote_url : null);
        }

        if (git_guided_push_btn != null) {
            git_guided_push_btn.set_sensitive(true);
        }
    }

    private void set_guided_key_ui_visibility(bool has_key) {
        var presentation = GitSyncPresenter.guided_ssh_key_ui(
            has_key,
            git_guided_github_authenticated,
            git_guided_public_key
        );
        if (git_guided_missing_key_box != null) {
            git_guided_missing_key_box.set_visible(presentation.missing_key_visible);
        }
        if (git_guided_key_ready_box != null) {
            git_guided_key_ready_box.set_visible(presentation.key_ready_visible);
        }
        if (git_guided_copy_key_btn != null) {
            git_guided_copy_key_btn.set_sensitive(presentation.copy_key_sensitive);
        }
        if (git_guided_open_keys_btn != null) {
            git_guided_open_keys_btn.set_visible(presentation.open_keys_visible);
        }
    }

    private string read_text_file_or_empty(string path) {
        try {
            string content;
            FileUtils.get_contents(path, out content);
            return content ?? "";
        } catch (Error e) {
            return "";
        }
    }

    private string? home_directory() {
        var home = home_directory_override ?? Environment.get_home_dir();
        if (home == null || home.strip().length == 0) {
            return null;
        }
        return home;
    }

    private string? guided_public_key_path_or_null() {
        var home = home_directory();
        if (home == null) {
            return null;
        }
        var ed = Path.build_filename(home, ".ssh", "id_ed25519.pub");
        if (FileUtils.test(ed, FileTest.EXISTS)) {
            return ed;
        }
        var rsa = Path.build_filename(home, ".ssh", "id_rsa.pub");
        if (FileUtils.test(rsa, FileTest.EXISTS)) {
            return rsa;
        }
        return null;
    }

    private async void check_guided_ssh_state() {
        if (git_guided_check_running) {
            return;
        }
        git_guided_check_running = true;
        git_guided_ssh_status_label.set_text("Checking SSH setup...");

        var pub_path = guided_public_key_path_or_null();
        if (pub_path == null) {
            git_guided_github_authenticated = false;
            git_guided_public_key = "";
            git_guided_pubkey_view.buffer.set_text("", -1);
            set_guided_key_ui_visibility(false);
            git_guided_ssh_status_label.set_text("No SSH key found. Enter your email address and generate one.");
            git_guided_check_running = false;
            return;
        }

        git_guided_public_key = read_text_file_or_empty(pub_path).strip();
        git_guided_pubkey_view.buffer.set_text(git_guided_public_key, -1);
        if (git_guided_public_key.length == 0) {
            // An empty or unreadable key file is no key: show the generate controls instead of an
            // empty "key ready" box that hides them.
            git_guided_github_authenticated = false;
            set_guided_key_ui_visibility(false);
            git_guided_ssh_status_label.set_text("No SSH key found. Enter your email address and generate one.");
            git_guided_check_running = false;
            return;
        }
        set_guided_key_ui_visibility(true);

        var probe_result = GitSyncPresenter.guided_ssh_probe_status(
            yield controller.probe_github_ssh()
        );
        git_guided_github_authenticated = probe_result.authenticated;
        set_guided_key_ui_visibility(true);
        git_guided_ssh_status_label.set_text(probe_result.status_text);
        git_guided_check_running = false;
    }

    private async void generate_guided_ssh_key() {
        var email = git_guided_email_entry != null ? git_guided_email_entry.get_text().strip() : "";
        if (email.length == 0) {
            toast_requested("Email address is required.");
            return;
        }

        var home = home_directory();
        if (home == null) {
            error_reported("SSH key generation failed", "Home directory not available.");
            return;
        }
        var ssh_dir = Path.build_filename(home, ".ssh");
        var mkdir_result = DirUtils.create_with_parents(ssh_dir, 0700);
        if (mkdir_result != 0) {
            error_reported("SSH key generation failed",
                           "Could not create %s (errno=%d).".printf(ssh_dir, mkdir_result));
            return;
        }

        var key_path = Path.build_filename(ssh_dir, "id_ed25519");
        if (FileUtils.test(key_path, FileTest.EXISTS)) {
            toast_requested("Using existing id_ed25519 key.");
            check_guided_ssh_state.begin();
            return;
        }

        git_guided_generate_key_btn.set_sensitive(false);
        var keygen_result = yield controller.generate_ssh_key(email, key_path);
        git_guided_generate_key_btn.set_sensitive(true);

        if (!FileUtils.test("%s.pub".printf(key_path), FileTest.EXISTS)) {
            error_reported("SSH key generation failed",
                           keygen_result.output.strip().length > 0
                               ? keygen_result.output.strip()
                               : "ssh-keygen did not create a public key.");
            return;
        }

        toast_requested("SSH key generated.");
        check_guided_ssh_state.begin();
    }

    private void copy_guided_public_key() {
        if (git_guided_public_key.strip().length == 0) {
            toast_requested("No public key to copy.");
            return;
        }
        if (!clipboard.set_text(git_guided_public_key)) {
            error_reported("Clipboard unavailable", "No display available.");
            return;
        }
        toast_requested("Public key copied.");
    }

    private void open_guided_github_ssh_keys_page() {
        try {
            uri_launcher.launch("https://github.com/settings/ssh/new");
        } catch (Error e) {
            error_reported("Failed to open browser", e.message);
        }
    }

    private void persist_guided_github_username() {
        if (git_guided_username_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the guided page is built; nothing does that
        }
        var username = git_guided_username_entry.get_text().strip();
        controller.set_saved_github_username(username);
    }

    private void refresh_guided_next_button_state() {
        if (git_guided_next_btn == null || git_guided_username_entry == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: guard for a call before the guided page is built; nothing does that
        }
        git_guided_next_btn.set_sensitive(git_guided_username_entry.get_text().strip().length > 0);
    }
}

}
