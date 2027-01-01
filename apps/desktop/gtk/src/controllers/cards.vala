namespace HolderLinux {

private class WaitingChange : Object {
    private SourceFunc resume;

    public WaitingChange(owned SourceFunc resume) {
        this.resume = (owned) resume;
    }

    public void start() {
        Idle.add(() => {
            resume();
            return Source.REMOVE;
        });
    }
}

internal class CardsController : Object {
    private MainController owner; // LCOV_EXCL_LINE: field declaration-only coverage artifact
    private bool saving_change = false;
    private Gee.ArrayList<WaitingChange> waiting_changes = new Gee.ArrayList<WaitingChange>();

    public CardsController(MainController owner) {
        this.owner = owner;
    }

    public async void create_card(string? parent_card_id = null) {
        var default_title = default_title_for_parent(parent_card_id);
        yield create_card_with_content(
            default_title,
            "# %s\n\n".printf(default_title),
            parent_card_id,
            "New card created"
        );
    }

    public async void create_card_with_title(string title, string? parent_card_id = null) {
        var clean_title = title.strip();
        if (clean_title.length == 0) {
            owner.error_reported("Card title required", "Please enter a non-empty title.");
            return;
        }
        yield create_card_with_content(
            clean_title,
            "# %s\n\n".printf(clean_title),
            parent_card_id,
            "Created card: %s".printf(clean_title)
        );
    }

    public async void create_card_with_content(string title,
                                               string content,
                                               string? parent_card_id,
                                               string success_toast,
                                               string? from_message_id = null,
                                               string? message_source = null) {
        if (owner.create_card_in_flight) {
            owner.status_changed("Create card already in progress...");
            return;
        }
        if (owner.api == null) {
            owner.error_reported("Create card unavailable", "API client is not connected.");
            return;
        }

        if (owner.current_project == null) {
            var selected = owner.project_selection.get_selected_item() as Project;
            if (selected != null) {
                owner.current_project = selected;
            }
        }
        if (owner.current_project == null) {
            owner.error_reported("No project selected", "Select or create a project first.");
            return;
        }

        owner.create_card_in_flight = true;
        var project_id = owner.current_project.project_id; // Someone can switch project meanwhile.
        owner.status_changed("Creating new card...");
        try {
            var new_id = yield owner.api.create_card(
                project_id,
                title,
                content,
                parent_card_id,
                from_message_id != null
            );
            var toast = success_toast;
            if (from_message_id != null) {
                try {
                    yield owner.api.create_card_link(
                        project_id, new_id, from_message_id, "derived_from",
                        message_source, "ai_message"
                    );
                } catch (Error e) {
                    // The text is safely in the card, so this is no reason to call the copy a failure.
                    warning("Cannot link a card to the Assistant reply it came from: %s", e.message);
                    toast = "Copied to a new card, but it couldn't be linked to the reply";
                }
            }
            var cards = yield owner.api.list_cards(project_id, "recent");
            var still_here = owner.selected_project_id() == project_id;
            if (still_here) owner.replace_cards(cards);
            if (still_here && owner.has_card_summary(new_id)) {
                owner.card_selection_requested(new_id);
            }

            owner.emit_activity(
                "result.card.create",
                "Created card: %s".printf(title),
                project_id,
                new_id,
                new CardCreatedDetails(title, parent_card_id)
            );
            owner.toast_requested(toast);
            owner.status_changed("Created new card");
        } catch (Error e) {
            owner.emit_activity(
                "result.card.create_failed",
                "Failed to create card: %s".printf(e.message),
                project_id,
                null
            );
            owner.error_reported("Failed to create card", e.message);
        } finally {
            owner.create_card_in_flight = false;
        }
    }

    // The title of a card in the loaded project, or null when it is not loaded.
    private string? loaded_card_title(string card_id) {
        for (uint i = 0; i < owner.card_store.get_n_items(); i++) {
            var card = owner.card_store.get_item(i) as CardSummary;
            if (card != null && card.card_id == card_id) {
                return card.title;
            }
        }
        return null;
    }

    private string default_title_for_parent(string? parent_card_id) {
        if (parent_card_id == null || parent_card_id.strip().length == 0) {
            return "Untitled";
        }
        var parent_title = loaded_card_title(parent_card_id);
        if (parent_title == null || parent_title.strip().length == 0) {
            return "Untitled";
        }

        var base_title = "Untitled child of %s".printf(parent_title);
        int next_suffix = 1;
        for (uint i = 0; i < owner.card_store.get_n_items(); i++) {
            var card = owner.card_store.get_item(i) as CardSummary;
            if (card == null || card.parent_card_id != parent_card_id) {
                continue;
            }
            if (card.title == base_title) {
                next_suffix = int.max(next_suffix, 2);
                continue;
            }
            if (!card.title.has_prefix(base_title + " ")) {
                continue;
            }
            var suffix_text = card.title.substring((base_title + " ").length).strip();
            int parsed_suffix = 0;
            if (int.try_parse(suffix_text, out parsed_suffix) && parsed_suffix >= 2) {
                next_suffix = int.max(next_suffix, parsed_suffix + 1);
            }
        }

        if (next_suffix == 1) {
            return base_title;
        }
        return "%s %d".printf(base_title, next_suffix);
    }

    // Changes are saved one at a time in the order they were asked for: sent together, the daemon
    // could finish them in another order than the one on the board.
    private async void wait_for_turn() {
        if (!saving_change) {
            saving_change = true;
            return;
        }
        waiting_changes.add(new WaitingChange(wait_for_turn.callback));
        yield;
    }

    private void end_turn(bool saved) {
        if (waiting_changes.size == 0) {
            saving_change = false;
        } else {
            waiting_changes.remove_at(0).start();
        }
        if (!saved || !saving_change) owner.card_changes_settled(saved);
    }

    public bool has_waiting_changes() {
        return saving_change;
    }

    public async void move_card_by_intent(string card_id,
                                          string intent,
                                          string? target_card_id = null,
                                          string? parent_card_id = null) {
        if (owner.api == null) {
            return;
        }
        var api = (!) owner.api;
        var selected = owner.project_selection.get_selected_item() as Project;
        if (selected == null) {
            owner.error_reported("Move card failed", "Select a project first.");
            return;
        }

        var selected_at_start = owner.selected_card_id();
        owner.card_change_started(selected.project_id, card_id, intent, target_card_id);
        yield wait_for_turn();
        Error? failure = null;
        try {
            yield api.move_card(selected.project_id, card_id, intent, target_card_id, parent_card_id);
        } catch (Error e) {
            failure = e;
        }
        end_turn(failure == null);
        owner.card_change_finished(selected.project_id, failure == null);

        if (failure != null) {
            var message = ((!) failure).message;
            owner.emit_activity(
                "result.card.move_failed",
                "Move card failed: %s".printf(message),
                selected.project_id,
                card_id
            );
            owner.error_reported("Move card failed", message);
            owner.reload_selected_project_cards_data.begin();
            return;
        }

        var target_title = target_card_id != null ? loaded_card_title(target_card_id) : null;
        if (intent == "into" && target_title != null && target_title.strip().length > 0) {
            owner.toast_requested("Moved card into %s".printf(target_title));
        }
        owner.emit_activity(
            "result.card.move",
            "Moved card (%s)".printf(intent),
            selected.project_id,
            card_id
        );
        owner.status_changed("Moved card");
        // The last of several changes loads the cards for all of them.
        if (saving_change) return;
        // Somebody who opened another card while this was saving stays there.
        var stayed = owner.selected_card_id() == selected_at_start;
        if (!(yield owner.reload_selected_project_cards_data())) {
            return;
        }
        if (stayed && owner.has_card_summary(card_id)) {
            owner.card_selection_requested(card_id);
        }
    }

    // How many cards are directly under one, for asking what should happen to them; -1 if that can't
    // be told, which has then been reported.
    public async int count_card_children(string card_id) {
        if (owner.api == null) {
            owner.error_reported("Move to trash unavailable", "API client is not connected.");
            return -1;
        }
        if (owner.current_project == null) {
            owner.error_reported("Move to trash failed", "Select a project first.");
            return -1;
        }
        try {
            return yield owner.api.count_card_children(owner.current_project.project_id, card_id);
        } catch (Error e) {
            owner.error_reported("Move to trash failed", e.message);
            return -1;
        }
    }

    public async void move_card_to_project(string card_id, Project target) {
        if (owner.api == null || owner.current_project == null) return;
        var project_id = ((!) owner.current_project).project_id;
        var card_title = loaded_card_title(card_id) ?? "card";
        // What is being written goes along.
        yield owner.save_before_navigation();
        if (owner.has_unsaved_editor_changes()) {
            owner.error_reported("Move card failed", "Save your changes first, then move the card.");
            return;
        }
        owner.status_changed("Moving the card…");
        var api = (!) owner.api;
        yield wait_for_turn();
        CardsMoved? moved = null;
        Error? failure = null;
        try {
            moved = yield api.move_card_to_project(project_id, card_id, target.project_id);
        } catch (Error e) {
            failure = e;
        }
        end_turn(failure == null);

        if (failure != null) {
            var details = ((!) failure).message;
            owner.emit_activity(
                "result.card.move_failed",
                "Move card failed: %s".printf(details),
                project_id,
                card_id
            );
            owner.error_reported("Move card failed", details);
            // For the changes before this one, which left it to the last.
            owner.reload_selected_project_cards_data.begin();
            return;
        }

        var message = ((!) moved).describe(card_title, target.label);
        owner.emit_activity("result.card.move", message, project_id, card_id);
        owner.status_changed("Moved card");
        owner.toast_requested(message);
        if (owner.current_project == null || ((!) owner.current_project).project_id != project_id) return;
        yield owner.reload_cards_for_selected_project();
        owner.card_trashed(card_id);
    }

    public async void move_card_to_trash(string card_id, bool trash_subtree = false) {
        if (owner.api == null) {
            owner.error_reported("Move to trash unavailable", "API client is not connected.");
            return;
        }
        if (owner.current_project == null) {
            owner.error_reported("Move to trash failed", "Select a project first.");
            return;
        }
        var project_id = owner.current_project.project_id;

        string card_title = "card";
        for (uint i = 0; i < owner.card_store.get_n_items(); i++) {
            var card = owner.card_store.get_item(i) as CardSummary;
            if (card != null && card.card_id == card_id) {
                card_title = card.title;
                break;
            }
        }

        var api = (!) owner.api;
        owner.card_change_started(project_id, card_id, "trash", null);
        yield wait_for_turn();
        Error? failure = null;
        try {
            yield api.delete_card(project_id, card_id, trash_subtree);
        } catch (Error e) {
            failure = e;
        }
        end_turn(failure == null);
        owner.card_change_finished(project_id, failure == null);

        if (failure != null) {
            var message = ((!) failure).message;
            owner.emit_activity(
                "result.card.trash_failed",
                "Move to trash failed: %s".printf(message),
                project_id,
                card_id
            );
            owner.error_reported("Move to trash failed", message);
            owner.reload_selected_project_cards_data.begin();
            return;
        }

        var moved_text = trash_subtree
            ? "Moved \"%s\" and the cards inside it to Trash".printf(card_title)
            : "Moved \"%s\" to Trash".printf(card_title);
        owner.emit_activity(
            "result.card.trash",
            moved_text,
            project_id,
            card_id,
            new CardTrashedDetails(card_title)
        );
        owner.status_changed("Moved card to trash");
        owner.toast_requested(moved_text);
        yield owner.reload_cards_for_selected_project();
        owner.card_trashed(card_id);
    }
}

}
