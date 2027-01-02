namespace HolderLinux {

public class ToolboxPane : Object {
    // Internal so the app view tests, built into the same program, can raise the tools' signals.
    internal ConnectionsToolView connections_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal TagsToolView tags_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal ResourcesToolView resources_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal ScriptsToolView scripts_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal MilestonesToolView milestones_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal HistoryToolView history_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal HistoryToolView project_history_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // Shown beside the card by the workspace, not here.
    internal CardDetailsPane card_details { get; private set; }
    // Shown instead of the card by the workspace, not here.
    internal ProjectPlacesPane places { get; private set; }
    // What Holder has been doing. About Holder → Troubleshooting shows it.
    internal DebugLog debug_log { get; private set; default = new DebugLog(); }
    // Shown along the bottom by the workspace, not here.
    internal TerminalPanel terminal_panel { get; private set; }
    internal TerminalToolView terminal_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal FlowboardToolView flowboard_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal TrashToolView trash_tool; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GLib.ListStore? card_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? card_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IHolderApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Settings? settings; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public signal void error_reported(string title, string details);
    public signal void toast_requested(string message);
    public signal void flowboard_card_open_requested(string card_id);
    public signal void connections_card_open_requested(string card_id);
    public signal void tags_card_open_requested(string card_id);
    public signal void resources_card_open_requested(string card_id);
    public signal void milestones_card_open_requested(string card_id);
    public signal void resource_references_requested(ProjectResource resource);
    public signal void asset_preview_requested(ProjectResource resource, ResourceAsset asset);
    public signal void storage_requested(string project_id);
    public signal void project_resources_loaded(string project_id,
                                                Gee.ArrayList<ProjectResource> resources);
    public signal void connections_card_create_child_requested(string card_id);
    public signal void flowboard_card_move_to_trash_requested(string card_id);
    public signal void flowboard_card_move_to_project_requested(string card_id);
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
    public signal void python_requested();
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
        build_tools();
    }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        if (connections_tool != null) {
            connections_tool.set_api_client(api);
        }
        if (tags_tool != null) {
            tags_tool.set_api_client(api);
        }
        if (resources_tool != null) {
            resources_tool.set_api_client(api);
        }
        if (scripts_tool != null) scripts_tool.set_api_client(api as IScriptsApi);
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
    }

    public void set_activity_log_store(ActivityLogStore store) {
        debug_log.bind_activity_log(store);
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
        if (scripts_tool != null) scripts_tool.set_project_selection(project_selection);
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

    public void log_debug(string line) {
        debug_log.append(line);
    }

    private void bind_flowboard_listener_signals() {
        flowboard_tool.card_open_requested.connect((card_id) => {
            flowboard_card_open_requested(card_id);
        });
        flowboard_tool.card_move_to_project_requested.connect((card_id) => {
            flowboard_card_move_to_project_requested(card_id);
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
            selection_matches(project, card, project_id, card_id)) {
            history_tool.refresh();
        }
        if (project != null && ((!) project).project_id == project_id) {
            project_history_tool.refresh();
        }
    }

    private void build_tools() {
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
        resources_tool.storage_requested.connect((project_id) => { storage_requested(project_id); });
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

        scripts_tool = new ScriptsToolView();
        scripts_tool.toast_requested.connect((message) => { toast_requested(message); });
        scripts_tool.python_requested.connect(() => { python_requested(); });
        scripts_tool.set_api_client(api as IScriptsApi);
        scripts_tool.set_project_selection(project_selection);
        places.add(scripts_tool);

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

        terminal_tool = new TerminalToolView();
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
        terminal_panel = new TerminalPanel(terminal_tool);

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
    }

    public void set_connections_internal_links(Gee.ArrayList<string> link_targets) {
        if (connections_tool != null) {
            connections_tool.set_internal_links(link_targets);
        }
    }

    // One of the project's places, or null when a card is on show again. The graph and the board can
    // be about the open card: the graph is then drawn around it, and the board shows it among its
    // neighbours.
    public void show_place(string? place_id, bool about_card = false) {
        connections_tool.show_whole_project(place_id == "connections" && !about_card);
        connections_tool.set_tool_visible(place_id == "connections");
        milestones_tool.set_tool_visible(place_id == "milestones");
        project_history_tool.set_tool_visible(place_id == "history");
        scripts_tool.set_tool_visible(place_id == "scripts");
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

    private static bool selection_matches(Project? selected_project,
                                          CardSummary? selected_card,
                                          string project_id,
                                          string card_id) {
        return selected_project != null
            && selected_card != null
            && selected_project.project_id == project_id
            && selected_card.card_id == card_id;
    }
}

}
