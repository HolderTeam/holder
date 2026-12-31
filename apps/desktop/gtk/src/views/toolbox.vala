namespace HolderLinux {

public class ToolboxPane : Object {
    // Internal so the app view tests, built into the same program, can raise the tools' signals.
    internal ConnectionsToolView connections_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal TagsToolView tags_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal GitSyncToolView git_sync_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal ResourcesToolView resources_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal MilestonesToolView milestones_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal HistoryToolView history_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal HistoryToolView project_history_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // Shown beside the card by the workspace, not here.
    internal CardDetailsPane card_details { get; private set; }
    // Shown instead of the card by the workspace, not here.
    internal ProjectPlacesPane places { get; private set; }
    internal DebugToolView debug_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal TerminalToolView terminal_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal FlowboardToolView flowboard_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal TrashToolView trash_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gee.HashMap<string, IToolShellAdapter> tool_adapters; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ToolShell? tool_shell; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Stack? toolbox_stack; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private NavigationBreadcrumbs? header_breadcrumbs; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GLib.ListStore? card_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? card_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IHolderApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Settings? settings; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ActivityLogStore? activity_log_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool navigation_loading = false;
    public Gtk.Revealer widget { get; private set; }

    public signal void error_reported(string title, string details);
    public signal void toast_requested(string message);
    public signal void flowboard_card_open_requested(string card_id);
    public signal void connections_card_open_requested(string card_id);
    public signal void tags_card_open_requested(string card_id);
    public signal void resources_card_open_requested(string card_id);
    public signal void milestones_card_open_requested(string card_id);
    public signal void git_conflict_card_open_requested(string project_id, string card_id);
    public signal void git_compare_conflict_requested(string project_id, string original_id, string copy_id);
    public signal void git_project_pulled(string project_id);
    public signal void resource_references_requested(ProjectResource resource);
    public signal void asset_preview_requested(ProjectResource resource, ResourceAsset asset);
    public signal void project_resources_loaded(string project_id,
                                                Gee.ArrayList<ProjectResource> resources);
    public signal void connections_card_create_child_requested(string card_id);
    public signal void flowboard_card_move_to_trash_requested(string card_id);
    public signal void flowboard_move_intent_requested(string card_id,
                                                       string project_id,
                                                       string intent,
                                                       string? target_card_id,
                                                       string? parent_card_id);
    public signal void flowboard_new_card_requested(string? parent_card_id);
    public signal void history_copy_as_card_requested(string title, string content);
    public signal void history_restore_succeeded(string project_id, string card_id);
    public signal void history_card_open_requested(string card_id);
    public signal void history_ai_thread_open_requested(string thread_id);
    public signal void save_recovery_file_requested();
    public signal void graph_requested();
    public signal void place_requested(string place_id);
    public signal void place_help_requested(string place_id);
    public signal void history_version_opened();
    public signal void terminal_copy_to_card_requested(string text);
    public signal void activity_requested(string kind,
                                          string message,
                                          string? project_id,
                                          string? card_id,
                                          ActivityDetails? details);
    public signal void breadcrumb_navigation_requested(string tool_id,
                                                       int segment_index,
                                                       string? project_id,
                                                       string? card_id);

    public ToolboxPane() {
        tool_adapters = new Gee.HashMap<string, IToolShellAdapter>();
        widget = new Gtk.Revealer();
        widget.set_transition_type(Gtk.RevealerTransitionType.SLIDE_UP);
        widget.set_reveal_child(false);
        widget.set_child(build_ui());
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        if (connections_tool != null) {
            connections_tool.set_api_client(api);
        }
        if (tags_tool != null) {
            tags_tool.set_api_client(api);
        }
        if (git_sync_tool != null) {
            git_sync_tool.set_api_client(api);
        }
        if (resources_tool != null) {
            resources_tool.set_api_client(api);
        }
        if (milestones_tool != null) {
            milestones_tool.set_api_client(api);
        }
        if (history_tool != null) {
            history_tool.set_api_client(api);
            project_history_tool.set_api_client(api);
        }
        if (trash_tool != null) {
            trash_tool.set_api_client(api);
        }
    }

    public void set_settings(Settings? settings) {
        this.settings = settings;
        if (connections_tool != null) {
            connections_tool.set_settings(settings);
        }
        if (git_sync_tool != null) {
            git_sync_tool.set_settings(settings);
        }
    }

    public void set_activity_log_store(ActivityLogStore store) {
        activity_log_store = store;
        if (debug_tool != null) {
            debug_tool.bind_activity_log(store);
        }
    }

    public void bind_connections_context(Gtk.SingleSelection project_selection,
                                         GLib.ListStore card_store,
                                         Gtk.SingleSelection card_selection) {
        this.project_selection = project_selection;
        this.card_store = card_store;
        this.card_selection = card_selection;

        if (connections_tool != null) {
            connections_tool.bind_context(project_selection, card_store, card_selection);
        }
        if (tags_tool != null) {
            tags_tool.bind_context(project_selection, card_selection);
        }
        if (milestones_tool != null) {
            milestones_tool.bind_context(project_selection, card_store, card_selection);
        }
        if (history_tool != null) {
            history_tool.bind_context(project_selection, card_selection);
            project_history_tool.bind_context(project_selection, card_selection);
        }
        if (terminal_tool != null) {
            terminal_tool.bind_context(project_selection, card_selection);
        }

        project_selection.notify["selected"].connect(() => {
            apply_shell_state();
        });
        card_selection.notify["selected"].connect(() => {
            apply_shell_state();
        });
        card_store.items_changed.connect((position, removed, added) => {
            apply_shell_state();
        });
        apply_shell_state();
        if (git_sync_tool != null) {
            git_sync_tool.set_project_selection(project_selection);
        }
        if (resources_tool != null) {
            resources_tool.set_project_selection(project_selection);
        }
        if (trash_tool != null) {
            trash_tool.set_project_selection(project_selection);
        }
    }

    public void bind_flowboard_controller(FlowboardController controller) {
        if (flowboard_tool == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the tools are created in the constructor, so this is never null
        }
        flowboard_tool.bind_controller(controller);
    }

    public void set_reveal_child(bool reveal) {
        widget.set_reveal_child(reveal);
    }

    public bool terminal_captures_application_shortcuts(Gtk.Widget? focus) {
        return terminal_tool != null &&
            terminal_tool.captures_application_shortcuts(focus);
    }

    public void log_debug(string line) {
        if (debug_tool != null) {
            debug_tool.append_log_line(line);
        }
    }

    private void bind_flowboard_listener_signals() {
        flowboard_tool.card_open_requested.connect((card_id) => {
            flowboard_card_open_requested(card_id);
        });
        flowboard_tool.card_move_to_trash_requested.connect((card_id) => {
            flowboard_card_move_to_trash_requested(card_id);
        });
        flowboard_tool.move_intent_requested.connect((card_id, project_id, intent, target_card_id, parent_card_id) => {
            flowboard_move_intent_requested(card_id, project_id, intent, target_card_id, parent_card_id);
        });
        flowboard_tool.new_card_requested.connect((parent_card_id) => {
            flowboard_new_card_requested(parent_card_id);
        });
        flowboard_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
    }

    private void bind_history_signals(HistoryToolView tool) {
        tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        tool.copy_as_card_requested.connect((title, content) => {
            history_copy_as_card_requested(title, content);
        });
        tool.restore_succeeded.connect((project_id, card_id) => {
            history_restore_succeeded(project_id, card_id);
        });
        tool.debug_log_requested.connect((line) => {
            log_debug(line);
        });
    }

    public void refresh_trash() {
        if (trash_tool != null) {
            trash_tool.refresh();
        }
    }

    public void refresh_resources(string? select_resource_id = null) {
        if (resources_tool != null) {
            resources_tool.request_refresh(select_resource_id);
        }
    }

    public void refresh_milestones() {
        if (milestones_tool != null) {
            milestones_tool.refresh();
        }
    }

    public void refresh_history(string project_id, string card_id) {
        var project = project_selection != null
            ? project_selection.get_selected_item() as Project : null;
        var card = card_selection != null
            ? card_selection.get_selected_item() as CardSummary : null;
        if (history_tool != null &&
            ToolboxHeaderBreadcrumbs.selection_matches(project, card, project_id, card_id)) {
            history_tool.refresh();
        }
        if (project != null && ((!) project).project_id == project_id) {
            project_history_tool.refresh();
        }
    }

    public void show_flowboard_projects_root() {
        if (flowboard_tool == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the tools are created in the constructor, so this is never null
        }
        flowboard_tool.show_projects_root();
        apply_shell_state();
    }

    public void show_flowboard_project_root() {
        if (flowboard_tool == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the tools are created in the constructor, so this is never null
        }
        flowboard_tool.show_project_root();
        apply_shell_state();
    }

    public void show_connections_projects_root() {
        if (connections_tool == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the tools are created in the constructor, so this is never null
        }
        connections_tool.navigate_to_projects_root.begin(null);
        apply_shell_state();
    }

    public void set_navigation_loading(bool loading) {
        navigation_loading = loading;
        apply_shell_state();
    }

    private Gtk.Widget build_ui() {
        var frame = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        frame.update_property(Gtk.AccessibleProperty.LABEL, "Toolbox", -1);
        frame.set_margin_top(6);
        frame.set_margin_bottom(6);
        frame.set_margin_start(6);
        frame.set_margin_end(6);
        frame.add_css_class("toolbar");

        var switcher = new Gtk.StackSwitcher();
        switcher.update_property(Gtk.AccessibleProperty.LABEL, "Toolbox tool switcher", -1);
        header_breadcrumbs = new NavigationBreadcrumbs();
        header_breadcrumbs.segment_activated.connect((index) => {
            on_header_breadcrumb_clicked(index);
        });
        tool_shell = new ToolShell((!) header_breadcrumbs, switcher);
        frame.append((!) tool_shell.widget);

        var stack = new Gtk.Stack();
        toolbox_stack = stack;
        stack.set_vexpand(true);
        stack.set_hexpand(true);
        switcher.set_stack(stack);
        stack.set_transition_type(Gtk.StackTransitionType.SLIDE_LEFT_RIGHT);

        places = new ProjectPlacesPane();
        places.help_requested.connect((place_id) => { place_help_requested(place_id); });
        places.open_card_requested.connect(() => { flowboard_tool.open_level_card(); });
        places.trail_activated.connect((index) => {
            if (places.shown == "flowboard") {
                flowboard_tool.show_trail_level(index);
            } else if (index == 0) {
                show_place("connections");
            }
        });

        flowboard_tool = new FlowboardToolView();
        flowboard_tool.trail_changed.connect(() => { refresh_trail(); });
        bind_flowboard_listener_signals();
        places.add(flowboard_tool);

        connections_tool = new ConnectionsToolView();
        connections_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        connections_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        connections_tool.debug_log_requested.connect((line) => {
            log_debug(line);
        });
        connections_tool.project_overview_requested.connect((project_id) => {
            breadcrumb_navigation_requested("connections", 1, project_id, null);
        });
        connections_tool.projects_root_requested.connect(() => {
            breadcrumb_navigation_requested("connections", 0, null, null);
        });
        connections_tool.card_open_requested.connect((card_id) => {
            connections_card_open_requested(card_id);
        });
        connections_tool.card_create_child_requested.connect((card_id) => {
            connections_card_create_child_requested(card_id);
        });
        connections_tool.set_api_client(api);
        connections_tool.set_settings(settings);
        if (project_selection != null && card_store != null && card_selection != null) {
            connections_tool.bind_context(project_selection, card_store, card_selection); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: build_ui runs from the constructor, before a context can be bound
        }

        places.add(connections_tool);
        connections_tool.set_tool_visible(false);
        connections_tool.graph_requested.connect(() => { graph_requested(); });

        tags_tool = new TagsToolView();
        tags_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        tags_tool.card_open_requested.connect((card_id) => {
            tags_card_open_requested(card_id);
        });
        tags_tool.set_api_client(api);
        if (project_selection != null && card_selection != null) {
            tags_tool.bind_context(project_selection, card_selection); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: build_ui runs from the constructor, before a context can be bound
        }
        tags_tool.set_tool_visible(false);

        resources_tool = new ResourcesToolView();
        resources_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        resources_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        resources_tool.asset_preview_requested.connect((resource, asset) => {
            asset_preview_requested(resource, asset);
        });
        resources_tool.card_open_requested.connect((card_id) => {
            resources_card_open_requested(card_id);
        });
        resources_tool.resource_references_requested.connect((resource) => {
            resource_references_requested(resource);
        });
        resources_tool.project_resources_loaded.connect((project_id, resources) => {
            project_resources_loaded(project_id, resources);
        });
        resources_tool.activity_requested.connect((kind, message, project_id, resource_id, details) => {
            activity_requested(kind, message, project_id, resource_id, details);
        });
        resources_tool.set_api_client(api);
        resources_tool.set_project_selection(project_selection);
        places.add(resources_tool);

        milestones_tool = new MilestonesToolView();
        milestones_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        milestones_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        milestones_tool.card_open_requested.connect((card_id) => {
            milestones_card_open_requested(card_id);
        });
        milestones_tool.set_api_client(api);
        if (project_selection != null && card_store != null && card_selection != null) {
            milestones_tool.bind_context(project_selection, card_store, card_selection); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: build_ui runs from the constructor, before a context can be bound
        }
        places.add(milestones_tool);
        milestones_tool.set_tool_visible(false);

        history_tool = new HistoryToolView();
        bind_history_signals(history_tool);
        history_tool.version_opened.connect(() => { history_version_opened(); });
        history_tool.set_tool_visible(false);

        project_history_tool = new HistoryToolView(HistoryPart.PROJECT);
        bind_history_signals(project_history_tool);
        project_history_tool.project_history_card_open_requested.connect((card_id) => {
            history_card_open_requested(card_id);
        });
        project_history_tool.project_history_resource_open_requested.connect((resource_id) => {
            place_requested("resources");
            refresh_resources(resource_id);
        });
        project_history_tool.project_history_ai_thread_open_requested.connect((thread_id) => {
            history_ai_thread_open_requested(thread_id);
        });
        places.add(project_history_tool);
        project_history_tool.set_tool_visible(false);

        card_details = new CardDetailsPane(connections_tool, tags_tool, history_tool);

        git_sync_tool = new GitSyncToolView();
        tool_adapters.set("git", git_sync_tool);
        git_sync_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        git_sync_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        git_sync_tool.conflict_card_open_requested.connect((project_id, card_id) => {
            git_conflict_card_open_requested(project_id, card_id);
        });
        git_sync_tool.compare_conflict_requested.connect((project_id, original_id, copy_id) => {
            git_compare_conflict_requested(project_id, original_id, copy_id);
        });
        git_sync_tool.save_recovery_file_requested.connect(() => {
            save_recovery_file_requested();
        });
        git_sync_tool.project_pulled.connect((project_id) => {
            git_project_pulled(project_id);
        });
        git_sync_tool.repository_history_changed.connect((project_id) => {
            var card = card_selection != null
                ? card_selection.get_selected_item() as CardSummary : null;
            if (card != null) refresh_history(project_id, card.card_id);
        });
        git_sync_tool.activity_requested.connect((kind, message, project_id, card_id, details) => {
            activity_requested(kind, message, project_id, card_id, details);
        });
        git_sync_tool.set_api_client(api);
        git_sync_tool.set_settings(settings);
        git_sync_tool.set_project_selection(project_selection);

        var git_page = stack.add_titled(git_sync_tool.widget, "git", "Git Sync");
        git_page.set_icon_name("folder-remote-symbolic");

        terminal_tool = new TerminalToolView();
        tool_adapters.set("terminals", terminal_tool);
        terminal_tool.debug_log_requested.connect((line) => {
            log_debug(line);
        });
        terminal_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        terminal_tool.copy_to_card_requested.connect((text) => {
            terminal_copy_to_card_requested(text);
        });
        if (project_selection != null && card_selection != null) {
            terminal_tool.bind_context(project_selection, card_selection); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: build_ui runs from the constructor, before a context can be bound
        }
        var terminals_page = stack.add_titled(terminal_tool.widget, "terminals", "Terminals");
        terminals_page.set_icon_name("utilities-terminal-symbolic");

        trash_tool = new TrashToolView();
        trash_tool.error_reported.connect((title_text, details) => {
            error_reported(title_text, details);
        });
        trash_tool.toast_requested.connect((message) => {
            toast_requested(message);
        });
        trash_tool.activity_requested.connect((kind, message, project_id, card_id, details) => {
            activity_requested(kind, message, project_id, card_id, details);
        });
        trash_tool.set_api_client(api);
        trash_tool.set_project_selection(project_selection);
        places.add(trash_tool);

        debug_tool = new DebugToolView();
        if (activity_log_store != null) {
            debug_tool.bind_activity_log((!) activity_log_store); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: build_ui runs from the constructor, before a context can be bound
        }
        tool_adapters.set("debug", debug_tool);
        var debug_page = stack.add_titled(debug_tool.widget, "debug", "Debug");
        debug_page.set_icon_name("view-reveal-symbolic");

        stack.notify["visible-child"].connect(() => { apply_shell_state(); });
        apply_shell_state();

        var scroller = new Gtk.ScrolledWindow();
        scroller.set_vexpand(true);
        scroller.set_min_content_height(180);
        scroller.set_child(stack);
        ((!) tool_shell).set_content_widget(scroller);
        ((!) tool_shell).set_actions_widget(null);
        ((!) tool_shell).set_loading(navigation_loading);

        return frame;
    }

    public void set_connections_internal_links(Gee.ArrayList<string> link_targets) {
        if (connections_tool != null) {
            connections_tool.set_internal_links(link_targets);
        }
    }

    public void show_tool(string tool_id) {
        if (toolbox_stack == null || tool_id.strip().length == 0) {
            return;
        }
        ((!) toolbox_stack).set_visible_child_name(tool_id);
        apply_shell_state();
    }

    // One of the project's places, or null when a card is on show again. The graph and the board can
    // be about the open card: the graph is then drawn around it, and the board shows it among its
    // neighbours.
    public void show_place(string? place_id, bool about_card = false) {
        connections_tool.show_whole_project(place_id == "connections" && !about_card);
        connections_tool.set_tool_visible(place_id == "connections");
        milestones_tool.set_tool_visible(place_id == "milestones");
        project_history_tool.set_tool_visible(place_id == "history");
        if (place_id == null) {
            places.hide();
            return;
        }
        places.show((!) place_id);
        if (place_id == "flowboard") {
            var card = about_card && card_selection != null
                ? card_selection.get_selected_item() as CardSummary : null;
            flowboard_tool.show_level_with(card != null ? ((!) card).card_id : null);
        } else if (place_id == "trash") {
            refresh_trash();
        }
        refresh_trail();
    }

    private void refresh_trail() {
        string[] trail = {};
        if (places.shown == "flowboard") trail = flowboard_tool.get_trail();
        if (places.shown == "connections") trail = connections_tool.get_trail();
        places.set_trail(trail, places.shown == "flowboard" && trail.length > 1);
    }

    public string project_label() {
        var project = project_selection != null ? project_selection.get_selected_item() as Project : null;
        return project != null ? ((!) project).label : "";
    }

    public void show_tag(string tag) {
        card_details.show_page("tags");
        if (tags_tool != null) {
            tags_tool.show_tag(tag);
        }
    }

    public bool is_showing_tool(string tool_id) {
        return current_tool_id() == tool_id;
    }

    public void request_flowboard_child_or_current_level_card() {
        var selected_card = card_selection != null
            ? card_selection.get_selected_item() as CardSummary
            : null;
        if (selected_card != null) {
            flowboard_new_card_requested(selected_card.card_id);
            return;
        }
        if (flowboard_tool != null) {
            flowboard_tool.request_create_card_here();
        }
    }

    private void refresh_tool_actions_row() {
        if (tool_shell == null || toolbox_stack == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
        }
        var child = toolbox_stack.get_visible_child();
        if (child == null) {
            ((!) tool_shell).set_actions_widget(null); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
        }
        var page = toolbox_stack.get_page(child);
        if (page == null || page.name == null) {
            ((!) tool_shell).set_actions_widget(null); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
        }
        var adapter = tool_adapters.get(page.name);
        if (adapter != null) {
            ((!) tool_shell).set_actions_widget(adapter.get_actions_widget());
            return;
        }
        ((!) tool_shell).set_actions_widget(null); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: every page in the stack has an adapter
    }

    private void apply_shell_state() {
        refresh_tool_actions_row();
        refresh_header_breadcrumbs();
        if (tool_shell != null) {
            ((!) tool_shell).set_loading(navigation_loading);
        }
    }

    private void refresh_header_breadcrumbs() {
        if (header_breadcrumbs == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the breadcrumbs are created in the constructor
        }

        var selected_project = project_selection != null
            ? project_selection.get_selected_item() as Project
            : null;
        var selected_card = card_selection != null
            ? card_selection.get_selected_item() as CardSummary
            : null;

        var page_name = current_tool_id();
        var adapter = tool_adapters.get(page_name);
        if (adapter != null) {
            var snapshot = adapter.get_scope_snapshot(selected_project, selected_card);
            ((!) header_breadcrumbs).set_segments(ToolboxHeaderBreadcrumbs.from_snapshot(snapshot));
            return;
        }

        // Every page in the stack has an adapter, so this fallback never runs.
        // LCOV_EXCL_START
        // GCOVR_EXCL_START
        string? page_title = null;
        if (toolbox_stack != null) {
            var visible = toolbox_stack.get_visible_child();
            if (visible != null) {
                var page = toolbox_stack.get_page(visible);
                if (page != null) {
                    page_title = page.title;
                }
            }
        }
        ((!) header_breadcrumbs).set_segments(
            ToolboxHeaderBreadcrumbs.from_selection(page_title, selected_project, selected_card)
        );
        // GCOVR_EXCL_STOP
        // LCOV_EXCL_STOP
    }

    private void on_header_breadcrumb_clicked(int segment_index) {
        var tool_id = current_tool_id();
        var selected_project = project_selection != null
            ? project_selection.get_selected_item() as Project
            : null;
        var selected_card = card_selection != null
            ? card_selection.get_selected_item() as CardSummary
            : null;
        var adapter = tool_adapters.get(tool_id);
        if (adapter != null) {
            var snapshot = adapter.get_scope_snapshot(selected_project, selected_card);
            breadcrumb_navigation_requested(
                tool_id,
                segment_index,
                snapshot.project_id,
                snapshot.card_id
            );
            return;
        }

        // Every page in the stack has an adapter, so this fallback never runs.
        // LCOV_EXCL_START
        // GCOVR_EXCL_START
        breadcrumb_navigation_requested(
            tool_id,
            segment_index,
            selected_project != null ? selected_project.project_id : null,
            selected_card != null ? selected_card.card_id : null
        );
        // GCOVR_EXCL_STOP
        // LCOV_EXCL_STOP
    }

    private string current_tool_id() {
        if (toolbox_stack == null) {
            return ToolboxHeaderBreadcrumbs.DEFAULT_TOOL_ID; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
        }
        var child = toolbox_stack.get_visible_child();
        if (child == null) {
            return ToolboxHeaderBreadcrumbs.DEFAULT_TOOL_ID; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the stack and shell are created in the constructor and the stack always shows a page
        }
        var page = toolbox_stack.get_page(child);
        return ToolboxHeaderBreadcrumbs.tool_id_for_page(page != null ? page.name : null);
    }

}

}
