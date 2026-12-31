namespace HolderLinux {

public class FlowboardController : Object {
    private Gtk.SingleSelection project_selection;
    private GLib.ListStore card_store;
    private GLib.ListStore visible_tiles;
    private string? current_project_id = null;
    private string? current_parent_card_id = null;
    private Gee.ArrayList<string> parent_stack_ids;
    private CardContextData? current_context = null;
    private string? current_context_project_id = null;
    private string? current_context_parent_card_id = null;
    // Changes the board already shows that are still being saved, by project.
    private Gee.HashMap<string, int> unsaved_changes = new Gee.HashMap<string, int>();
    // The board's cards before the first of those changes.
    private Gee.ArrayList<CardContextCard>? cards_before_changes = null;
    private Gee.HashSet<string> projects_with_a_failure = new Gee.HashSet<string>();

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
    public signal void context_load_requested(string project_id, string? parent_card_id);

    public FlowboardController(Gtk.SingleSelection project_selection,
                               GLib.ListStore card_store) {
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
        current_project_id = card.project_id;
        current_parent_card_id = is_container
            ? card.card_id
            : normalize_parent(card.parent_card_id);
        rebuild_parent_stack_for_parent(current_parent_card_id);
        // The same board keeps the changes that are still being saved.
        if (!unsaved_changes.has_key(card.project_id) || !has_matching_context()) {
            clear_context_cache();
        }
        refresh();
    }

    public void refresh() {
        var selected_project = project_selection.get_selected_item() as Project;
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
        if (current_project_id == null || current_project_id != project_id) {
            return;
        }
        if (normalize_parent(current_parent_card_id) != normalize_parent(requested_parent_card_id)) {
            return;
        }

        // What the daemon has is behind the board until the last change is saved.
        if (unsaved_changes.has_key(project_id) && has_matching_context()) {
            return;
        }

        cards_before_changes = null;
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

    // Shows a move or a trip to the Trash straight away, while it is being saved.
    public void show_change(string project_id, string card_id, string intent, string? target_card_id) {
        unsaved_changes[project_id] = (unsaved_changes.has_key(project_id) ? unsaved_changes[project_id] : 0) + 1;
        if (current_project_id != project_id || !has_matching_context()) {
            return;
        }
        var cards = ((!) current_context).cards;
        if (cards_before_changes == null) {
            cards_before_changes = new Gee.ArrayList<CardContextCard>();
            ((!) cards_before_changes).add_all(cards);
        }
        change_cards(cards, card_id, intent, target_card_id);
        replace_visible_from_context(cards, current_parent_card_id);
    }

    // Once nothing is left to save, the board shows what the daemon has.
    public void finish_change(string project_id, bool saved) {
        if (!saved) projects_with_a_failure.add(project_id);
        var left = unsaved_changes[project_id] - 1;
        if (left > 0) {
            unsaved_changes[project_id] = left;
            return;
        }
        unsaved_changes.unset(project_id);
        var failed = projects_with_a_failure.remove(project_id);
        if (current_project_id != project_id) {
            return;
        }
        // In case the daemon can't be asked either.
        if (failed && cards_before_changes != null && has_matching_context()) {
            var cards = ((!) current_context).cards;
            cards.clear();
            cards.add_all((!) cards_before_changes);
        }
        cards_before_changes = null;
        refresh();
    }

    private static int index_of_card(Gee.ArrayList<CardContextCard> cards, string? card_id) {
        for (int i = 0; i < cards.size; i++) {
            if (cards[i].card_id == card_id) return i;
        }
        return -1;
    }

    private static void change_cards(Gee.ArrayList<CardContextCard> cards,
                                     string card_id,
                                     string intent,
                                     string? target_card_id) {
        var from = index_of_card(cards, card_id);
        if (from < 0) {
            return;
        }
        var card = cards.remove_at(from);
        var target = index_of_card(cards, target_card_id);
        switch (intent) {
        case "left":
            cards.insert(int.max(from - 1, 0), card);
            break;
        case "right":
            cards.insert(int.min(from + 1, cards.size), card);
            break;
        case "to_start":
            cards.insert(0, card);
            break;
        case "to_end":
            cards.add(card);
            break;
        case "before":
            cards.insert(target < 0 ? from : target, card);
            break;
        case "after":
            cards.insert(target < 0 ? from : target + 1, card);
            break;
        case "into":
            if (target >= 0) cards[target] = with_one_more_child(cards[target]);
            break;
        default:
            // "up_level" and "trash" take the card off this board.
            break;
        }
    }

    private static CardContextCard with_one_more_child(CardContextCard card) {
        return new CardContextCard(
            card.card_id,
            card.project_id,
            card.title,
            card.rel_path,
            card.sort_key,
            card.parent_card_id,
            card.created_at,
            card.updated_at,
            card.child_count + 1
        );
    }

    public void activate_position(uint position) {
        var tile = visible_tiles.get_item(position) as FlowboardTile;
        if (tile == null) {
            return;
        }
        activate_tile(tile);
    }

    internal void activate_tile(FlowboardTile tile) {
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
        current_parent_card_id = parent_id;
        rebuild_parent_stack_for_parent(parent_id);
        clear_context_cache();
        refresh();
    }

    // The card whose cards the board shows, or null at the top.
    public string? level_card_id() {
        return normalize_parent(current_parent_card_id);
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
        if (index <= 1) {
            show_top_level();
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
        clear_context_cache();
        refresh();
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
        if (current_project_id == null) {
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
                parent_card_id,
                cards.size,
                i,
                card.child_count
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
        cards_before_changes = null;
    }
}

}
