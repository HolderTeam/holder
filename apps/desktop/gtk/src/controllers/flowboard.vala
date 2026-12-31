namespace HolderLinux {

public class FlowboardController : Object {
    private GLib.ListStore project_store;
    private Gtk.SingleSelection project_selection;
    private GLib.ListStore card_store;
    private GLib.ListStore visible_tiles;
    private string? current_project_id = null;
    private string? current_parent_card_id = null;
    private bool showing_projects = false;
    private Gee.ArrayList<string> parent_stack_ids;
    private CardContextData? current_context = null;
    private string? current_context_project_id = null;
    private string? current_context_parent_card_id = null;

    public signal void breadcrumb_segments_changed(Gee.ArrayList<FlowboardBreadcrumbSegment> segments);
    public signal void empty_message_changed(string text);
    public signal void card_open_requested(string card_id);
    public signal void move_intent_requested(string card_id,
                                             string project_id,
                                             string intent,
                                             string? target_card_id,
                                             string? parent_card_id);
    public signal void create_card_requested(string? parent_card_id);
    public signal void toast_requested(string message);
    public signal void project_overview_requested(string project_id);
    public signal void context_load_requested(string project_id, string? parent_card_id);

    public FlowboardController(GLib.ListStore project_store,
                               Gtk.SingleSelection project_selection,
                               GLib.ListStore card_store) {
        this.project_store = project_store;
        this.project_selection = project_selection;
        this.card_store = card_store;
        this.visible_tiles = new GLib.ListStore(typeof(FlowboardTile));
        this.parent_stack_ids = new Gee.ArrayList<string>();
    }

    public GLib.ListModel get_visible_model() {
        return visible_tiles;
    }

    public void focus_card(string card_id) {
        var card = find_card(card_id);
        if (card == null) {
            return;
        }
        bool is_container = has_children(card_id);
        showing_projects = false;
        current_project_id = card.project_id;
        current_parent_card_id = is_container
            ? card.card_id
            : normalize_parent(card.parent_card_id);
        rebuild_parent_stack_for_parent(current_parent_card_id);
        clear_context_cache();
        refresh();
    }

    public void refresh() {
        var selected_project = project_selection.get_selected_item() as Project;
        if (showing_projects && selected_project != null && selected_project.project_id != current_project_id) {
            showing_projects = false;
            current_project_id = selected_project.project_id;
            current_parent_card_id = null;
            parent_stack_ids.clear();
            clear_context_cache();
        }
        if (showing_projects) {
            replace_visible_with_projects();
            breadcrumb_segments_changed(build_breadcrumb_segments());
            if (visible_tiles.get_n_items() == 0) {
                empty_message_changed("No projects yet. Create one to get started.");
            } else {
                empty_message_changed("Select a project.");
            }
            return;
        }

        if (selected_project == null) {
            // During valid-to-valid navigation, Gtk selection can be transiently null.
            // Keep committed board state instead of flashing placeholder content.
            if (current_project_id != null) {
                return;
            }
            visible_tiles.remove_all();
            breadcrumb_segments_changed(build_breadcrumb_segments());
            empty_message_changed("Select a project to browse cards.");
            current_project_id = null;
            current_parent_card_id = null;
            parent_stack_ids.clear();
            clear_context_cache();
            return;
        }

        if (current_project_id != selected_project.project_id) {
            current_project_id = selected_project.project_id;
            current_parent_card_id = null;
            parent_stack_ids.clear();
            showing_projects = false;
            clear_context_cache();
        }

        if (current_parent_card_id != null
            && card_store.get_n_items() > 0
            && find_card(current_parent_card_id) == null) {
            current_parent_card_id = null;
            parent_stack_ids.clear();
            clear_context_cache();
        }

        context_load_requested(selected_project.project_id, current_parent_card_id);
        if (!has_matching_context()) {
            // Keep previously committed board content visible while next context is loading.
            // Only show explicit loading empty-state when nothing has been committed yet.
            if (visible_tiles.get_n_items() == 0) {
                var loading_segments = new Gee.ArrayList<FlowboardBreadcrumbSegment>();
                loading_segments.add(new FlowboardBreadcrumbSegment("Projects"));
                loading_segments.add(new FlowboardBreadcrumbSegment(selected_project.label));
                breadcrumb_segments_changed(loading_segments);
                empty_message_changed("Loading cards...");
            }
            return;
        }

        var context = (!) current_context;

        replace_visible_from_context(context.cards, current_parent_card_id);
        breadcrumb_segments_changed(build_breadcrumb_segments());
        if (visible_tiles.get_n_items() == 0) {
            empty_message_changed("No cards yet. Create one to get started.");
            return;
        }
        if (current_parent_card_id == null) {
            empty_message_changed("Drag card center onto another card to nest. Drag left/right edges to reorder.");
        } else {
            empty_message_changed("Inside nested cards. Enter opens item/folder. Backspace goes up.");
        }
    }

    public void apply_card_context(string project_id,
                                   string? requested_parent_card_id,
                                   CardContextData context) {
        if (showing_projects) {
            return;
        }
        if (current_project_id == null || current_project_id != project_id) {
            return;
        }
        if (normalize_parent(current_parent_card_id) != normalize_parent(requested_parent_card_id)) {
            return;
        }

        current_context = context;
        current_context_project_id = project_id;
        current_context_parent_card_id = normalize_parent(context.current_parent_card_id);
        current_parent_card_id = current_context_parent_card_id;
        rebuild_parent_stack_from_context(context);
        replace_visible_from_context(context.cards, current_parent_card_id);
        breadcrumb_segments_changed(build_breadcrumb_segments());
        if (visible_tiles.get_n_items() == 0) {
            empty_message_changed("No cards yet. Create one to get started.");
        } else {
            if (current_parent_card_id == null) {
                empty_message_changed("Drag card center onto another card to nest. Drag left/right edges to reorder.");
            } else {
                empty_message_changed("Inside nested cards. Enter opens item/folder. Backspace goes up.");
            }
        }
    }

    public void activate_position(uint position) {
        var tile = visible_tiles.get_item(position) as FlowboardTile;
        if (tile == null) {
            return;
        }
        activate_tile(tile);
    }

    internal void activate_tile(FlowboardTile tile) {
        if (tile.project_id != null) {
            project_overview_requested(tile.project_id);
            return;
        }
        if (tile.card_id == null) {
            return;
        }
        if (tile.is_container) {
            enter_card(tile.card_id);
            return;
        }
        card_open_requested(tile.card_id);
    }

    // The project's own cards, not the ones inside another card.
    public void show_top_level() {
        showing_projects = false;
        current_parent_card_id = null;
        parent_stack_ids.clear();
        clear_context_cache();
        refresh();
    }

    // The level where this card is one of the cards on the board.
    public void show_level_with(string? card_id) {
        var card = card_id != null ? find_card((!) card_id) : null;
        var parent_id = card != null ? normalize_parent(((!) card).parent_card_id) : null;
        if (parent_id == null) {
            show_top_level();
            return;
        }
        showing_projects = false;
        current_parent_card_id = parent_id;
        rebuild_parent_stack_for_parent(parent_id);
        clear_context_cache();
        refresh();
    }

    // The card whose cards the board shows, or null at the top.
    public string? level_card_id() {
        return showing_projects ? null : normalize_parent(current_parent_card_id);
    }

    public void open_card_from_context_menu(string card_id) {
        bool is_container = false;
        var tile = find_visible_tile_by_card_id(card_id);
        if (tile != null) {
            is_container = tile.is_container;
        } else {
            is_container = is_container_from_context(card_id);
        }
        activate_card(card_id, is_container);
    }

    public void move_card_up_level_from_context_menu(string card_id) {
        var card = find_card(card_id);
        if (card == null) {
            return;
        }
        var parent_id = normalize_parent(card.parent_card_id);
        if (parent_id == null) {
            return;
        }
        var parent = find_card(parent_id);
        string? new_parent = null;
        if (parent != null) {
            new_parent = normalize_parent(parent.parent_card_id);
        }
        emit_move_intent(card_id, "up_level", null, new_parent);
        var destination = destination_label_for_parent(new_parent);
        toast_requested("Moved %s into %s".printf(card.title, destination));
    }

    public void move_card_to_start_from_context_menu(string card_id) {
        if (find_card(card_id) == null) {
            return;
        }
        emit_move_intent(card_id, "to_start", null, null);
    }

    public void move_card_left_from_context_menu(string card_id) {
        if (find_card(card_id) == null) {
            return;
        }
        emit_move_intent(card_id, "left", null, null);
    }

    public void move_card_right_from_context_menu(string card_id) {
        if (find_card(card_id) == null) {
            return;
        }
        emit_move_intent(card_id, "right", null, null);
    }

    public void move_card_to_end_from_context_menu(string card_id) {
        if (find_card(card_id) == null) {
            return;
        }
        emit_move_intent(card_id, "to_end", null, null);
    }

    public void navigate_up() {
        if (parent_stack_ids.size == 0) {
            return;
        }
        parent_stack_ids.remove_at(parent_stack_ids.size - 1);
        if (parent_stack_ids.size == 0) {
            current_parent_card_id = null;
        } else {
            current_parent_card_id = parent_stack_ids[parent_stack_ids.size - 1];
        }
        clear_context_cache();
        refresh();
    }

    public void navigate_to_breadcrumb_index(int index) {
        if (index <= 0) {
            showing_projects = true;
            current_parent_card_id = null;
            parent_stack_ids.clear();
            clear_context_cache();
            refresh();
            return;
        }

        if (index == 1) {
            showing_projects = false;
            current_parent_card_id = null;
            parent_stack_ids.clear();
            clear_context_cache();
            refresh();
            var selected_project = project_selection.get_selected_item() as Project;
            if (selected_project != null) {
                project_overview_requested(selected_project.project_id);
            }
            return;
        }

        var stack_index = index - 2;
        if (stack_index < 0 || stack_index >= parent_stack_ids.size) {
            return;
        }
        current_parent_card_id = parent_stack_ids[stack_index];
        while (parent_stack_ids.size > stack_index + 1) {
            parent_stack_ids.remove_at(parent_stack_ids.size - 1);
        }
        showing_projects = false;
        clear_context_cache();
        refresh();
    }

    public bool is_showing_projects_root() {
        return showing_projects;
    }

    public bool is_showing_project_root_level() {
        return !showing_projects && normalize_parent(current_parent_card_id) == null;
    }

    public void on_card_drop(string source_card_id, string target_card_id, double target_x_fraction) {
        if (source_card_id == target_card_id) {
            return;
        }

        var source = find_card(source_card_id);
        var target = find_card(target_card_id);
        if (source == null || target == null) {
            return;
        }

        // Whatever side of the target it lands on, a card cannot go under its own descendant: "into"
        // makes it the descendant's child, and "before"/"after" make it a child of the descendant's
        // parent, which sits inside the card's own subtree.
        if (is_descendant(target.card_id, source.card_id)) {
            return;
        }

        if (target_x_fraction >= 0.25 && target_x_fraction <= 0.75) {
            toast_requested("Moved \"%s\" into \"%s\"".printf(source.title, target.title));
            emit_move_intent(source.card_id, "into", target.card_id, null);
        } else {
            var intent = target_x_fraction > 0.75 ? "after" : "before";
            emit_move_intent(source.card_id, intent, target.card_id, null);
        }
    }

    public void on_background_drop(string source_card_id) {
        var source = find_card(source_card_id);
        if (source == null) {
            return;
        }
        emit_move_intent(source.card_id, "to_end", null, null);
    }

    public void request_create_card_here() {
        if (showing_projects || current_project_id == null) {
            return;
        }
        create_card_requested(current_parent_card_id);
    }

    private void replace_visible_from_context(Gee.ArrayList<CardContextCard> cards, string? parent_card_id) {
        visible_tiles.remove_all();
        for (int i = 0; i < cards.size; i++) {
            var card = cards[i];
            var live = find_card(card.card_id);
            var title = live != null ? live.title : card.title;
            var updated_at = live != null ? live.updated_at : card.updated_at;
            visible_tiles.append(new FlowboardTile(
                "card:%s".printf(card.card_id),
                title,
                updated_at,
                card.child_count > 0,
                card.card_id,
                null,
                parent_card_id,
                cards.size,
                i,
                card.child_count
            ));
        }
    }

    private void replace_visible_with_projects() {
        visible_tiles.remove_all();
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = project_store.get_item(i) as Project;
            if (project == null) {
                continue;
            }
            visible_tiles.append(new FlowboardTile(
                "project:%s".printf(project.project_id),
                project.label,
                project.updated_at,
                true,
                null,
                project.project_id,
                null,
                0,
                0,
                project.root_card_count
            ));
        }
    }

    private CardSummary? find_card(string card_id) {
        for (uint i = 0; i < card_store.get_n_items(); i++) {
            var card = card_store.get_item(i) as CardSummary;
            if (card != null && card.card_id == card_id) {
                return card;
            }
        }
        return null;
    }

    private bool has_children(string card_id) {
        for (uint i = 0; i < card_store.get_n_items(); i++) {
            var card = card_store.get_item(i) as CardSummary;
            if (card == null) {
                continue;
            }
            if (normalize_parent(card.parent_card_id) == card_id) {
                return true;
            }
        }
        return false;
    }

    private bool is_descendant(string? candidate_parent_card_id, string card_id) {
        var source_cards = new Gee.ArrayList<CardSummary?>();
        for (uint i = 0; i < card_store.get_n_items(); i++) {
            source_cards.add(card_store.get_item(i) as CardSummary);
        }
        return is_descendant_in_cards(source_cards, candidate_parent_card_id, card_id);
    }

    internal static bool is_descendant_in_cards(Gee.ArrayList<CardSummary?> source_cards,
                                                string? candidate_parent_card_id,
                                                string card_id) {
        if (candidate_parent_card_id == null) {
            return false;
        }
        string? cursor = candidate_parent_card_id;
        int guard = 0;
        while (cursor != null && guard < 256) {
            if (cursor == card_id) {
                return true;
            }
            CardSummary? card = null;
            foreach (var candidate in source_cards) {
                if (candidate != null && candidate.card_id == cursor) {
                    card = candidate;
                    break;
                }
            }
            cursor = card == null ? null : normalize_parent(card.parent_card_id);
            guard++;
        }
        return false;
    }

    private Gee.ArrayList<FlowboardBreadcrumbSegment> build_breadcrumb_segments() {
        var segments = new Gee.ArrayList<FlowboardBreadcrumbSegment>();
        segments.add(new FlowboardBreadcrumbSegment("Projects"));
        if (showing_projects) {
            return segments;
        }
        if (has_matching_context()) {
            var context = (!) current_context;
            foreach (var crumb in context.breadcrumbs) {
                if (crumb.title.length > 0) {
                    segments.add(new FlowboardBreadcrumbSegment(crumb.title));
                }
            }
            return segments;
        }
        foreach (var parent_id in parent_stack_ids) {
            // LCOV_EXCL_START
            // GCOVR_EXCL_START
            // Fallback parent-stack breadcrumb path is unreachable from the public refresh/apply flows.
            var card = find_card(parent_id);
            if (card != null) {
                segments.add(new FlowboardBreadcrumbSegment(card.title));
            }
            // GCOVR_EXCL_STOP
            // LCOV_EXCL_STOP
        }
        return segments;
    }

    private bool has_matching_context() {
        if (current_context == null || current_context_project_id == null || current_project_id == null) {
            return false;
        }
        return current_context_project_id == current_project_id
            && normalize_parent(current_context_parent_card_id) == normalize_parent(current_parent_card_id);
    }

    private static string? normalize_parent(string? parent_card_id) {
        if (parent_card_id == null) {
            return null;
        }
        var trimmed = parent_card_id.strip();
        return trimmed.length == 0 ? null : trimmed;
    }

    private void emit_move_intent(string card_id,
                                  string intent,
                                  string? target_card_id,
                                  string? parent_card_id) {
        var selected_project = project_selection.get_selected_item() as Project;
        if (selected_project == null) {
            return;
        }
        move_intent_requested(
            card_id,
            selected_project.project_id,
            intent,
            target_card_id,
            parent_card_id
        );
    }

    private void activate_card(string card_id, bool is_container) {
        var card = find_card(card_id);
        if (card == null) {
            return;
        }
        if (is_container) {
            card_open_requested(card_id);
            enter_card(card_id);
            return;
        }
        card_open_requested(card_id);
    }

    private void enter_card(string card_id) {
        current_parent_card_id = card_id;
        parent_stack_ids.add(card_id);
        refresh();
    }

    private FlowboardTile? find_visible_tile_by_card_id(string card_id) {
        for (uint i = 0; i < visible_tiles.get_n_items(); i++) {
            var tile = visible_tiles.get_item(i) as FlowboardTile;
            if (tile != null && tile.card_id == card_id) {
                return tile;
            }
        }
        return null;
    }

    private bool is_container_from_context(string card_id) {
        if (current_context == null) {
            return false;
        }
        foreach (var card in current_context.cards) {
            if (card.card_id == card_id) {
                return card.child_count > 0;
            }
        }
        return false;
    }

    private void rebuild_parent_stack_for_parent(string? parent_card_id) {
        parent_stack_ids.clear();
        var chain = new Gee.ArrayList<string>();
        var cursor = normalize_parent(parent_card_id);
        int guard = 0;
        while (cursor != null && guard < 256) {
            chain.add(cursor);
            var parent = find_card(cursor);
            if (parent == null) {
                break;
            }
            cursor = normalize_parent(parent.parent_card_id);
            guard++;
        }
        for (int i = chain.size - 1; i >= 0; i--) {
            parent_stack_ids.add(chain[i]);
        }
    }

    private string destination_label_for_parent(string? parent_card_id) {
        var normalized = normalize_parent(parent_card_id);
        if (normalized != null) {
            var parent_card = find_card(normalized);
            if (parent_card != null) {
                return parent_card.title;
            }
        }
        var selected_project = project_selection.get_selected_item() as Project;
        if (selected_project != null) {
            return selected_project.label;
        }
        return "project";
    }

    private void rebuild_parent_stack_from_context(CardContextData context) {
        parent_stack_ids.clear();
        foreach (var crumb in context.breadcrumbs) {
            if (crumb.crumb_type == "card" && crumb.card_id != null && crumb.card_id.strip().length > 0) {
                parent_stack_ids.add(crumb.card_id.strip());
            }
        }
    }

    private void clear_context_cache() {
        current_context = null;
        current_context_project_id = null;
        current_context_parent_card_id = null;
    }
}

}
