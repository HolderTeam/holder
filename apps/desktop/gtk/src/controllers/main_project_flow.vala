namespace HolderLinux {

internal class MainProjectFlowController : Object {
    private MainController owner; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field declaration-only coverage artifact

    public MainProjectFlowController(MainController owner) {
        this.owner = owner;
    }

    public async void reload_everything() {
        var preferred_project_id = owner.selected_project_id();
        var preferred_card_id = owner.selected_card_id();
        yield reload_everything_with_selection(preferred_project_id, preferred_card_id);
    }

    public async void reload_everything_with_selection(string? preferred_project_id,
                                                       string? preferred_card_id,
                                                       bool allow_retry = true) {
        if (owner.api == null) {
            return;
        }

        var selected_at_start = owner.selected_card_id();
        owner.status_changed("Refreshing projects...");
        try {
            var projects = yield owner.api.list_projects();
            owner.replace_projects(projects);
            if (owner.project_store.get_n_items() == 0) {
                owner.current_project = null;
                owner.clear_cards();
                owner.set_editor_view_state("# No Projects\n\nCreate a project to start writing.", false);
                return;
            }

            var selected = false;
            if (preferred_project_id != null && owner.has_project_summary(preferred_project_id)) {
                owner.project_selection_requested(preferred_project_id);
                selected = true;
            }
            if (!selected) {
                var first_project = owner.project_store.get_item(0) as Project;
                if (first_project != null) {
                    owner.project_selection_requested(first_project.project_id);
                }
            }
            string? picked;
            var loaded = yield load_cards(selected_at_start, true, out picked);
            if (!loaded) {
                return;
            }
            if (picked != null) {
                keep_picked_card((!) picked);
            } else if (preferred_card_id != null) {
                if (owner.has_card_summary(preferred_card_id)) {
                    owner.card_selection_requested(preferred_card_id);
                } else if (owner.card_store.get_n_items() > 0) {
                    var first_card = owner.card_store.get_item(0) as CardSummary;
                    if (first_card != null) {
                        owner.card_selection_requested(first_card.card_id);
                    }
                }
            } else {
                owner.card_selection_requested(null);
            }
            owner.ai_status_refresh_requested();
        } catch (Error e) {
            if (allow_retry && (yield owner.backend_session_controller.try_reconnect_after_transport_error(e))) {
                yield reload_everything_with_selection(preferred_project_id, preferred_card_id, false);
                return;
            }
            owner.error_reported("Failed to refresh", e.message);
        }
    }

    public async void reload_cards_for_selected_project() {
        string? picked;
        var loaded = yield load_cards(owner.selected_card_id(), true, out picked);
        if (!loaded) {
            return;
        }
        if (picked != null) {
            keep_picked_card((!) picked);
        } else {
            owner.card_selection_requested(null);
        }
    }

    public async bool reload_selected_project_cards_data(bool allow_retry = true) {
        string? picked;
        return yield load_cards(owner.selected_card_id(), allow_retry, out picked);
    }

    private void keep_picked_card(string card_id) {
        // Already open or opening, unless the new list of cards took the selection away.
        if (owner.selected_card_id() != card_id) owner.card_selection_requested(card_id);
    }

    // [picked] is the card somebody chose while this was loading, if it is one of the project's.
    // False when it failed, or another project was opened meanwhile.
    private async bool load_cards(string? selected_at_start, bool allow_retry, out string? picked) {
        picked = null;
        if (owner.api == null) {
            return false;
        }

        var selected = owner.project_selection.get_selected_item() as Project;
        if (selected == null) {
            return false;
        }

        owner.current_project = selected;
        // A board move refreshes the list while the editor keeps its card and title.
        if (owner.current_card == null || owner.current_card.project_id != selected.project_id) {
            owner.window_title_changed(selected.label);
        }
        if (owner.project_cards_loading_status_id != 0) {
            owner.scheduler.cancel(owner.project_cards_loading_status_id);
            owner.project_cards_loading_status_id = 0;
        }
        var requested_project_id = selected.project_id;
        var requested_project_name = selected.name;
        owner.project_cards_loading_status_id = owner.scheduler.schedule_once(MainController.LOADING_STATUS_DEBOUNCE_MS, () => {
            owner.project_cards_loading_status_id = 0;
            var still_selected = owner.project_selection.get_selected_item() as Project;
            if (still_selected != null && still_selected.project_id == requested_project_id) {
                owner.status_changed("Loading cards for %s...".printf(requested_project_name));
            }
            return Source.REMOVE;
        });

        try {
            var cards = yield owner.api.list_cards(selected.project_id, "recent");
            var latest_selected = owner.project_selection.get_selected_item() as Project;
            if (latest_selected == null || latest_selected.project_id != requested_project_id) {
                return false;
            }
            if (owner.project_cards_loading_status_id != 0) {
                owner.scheduler.cancel(owner.project_cards_loading_status_id);
                owner.project_cards_loading_status_id = 0;
            }
            var chosen = owner.selected_card_id();
            if (chosen == selected_at_start) chosen = null;
            owner.replace_cards(cards);
            var selected_with_cards = owner.selected_card_id();
            yield owner.reload_ai_threads_for_project(selected.project_id);
            latest_selected = owner.project_selection.get_selected_item() as Project;
            if (latest_selected == null || latest_selected.project_id != requested_project_id) {
                return false;
            }
            var selected_now = owner.selected_card_id();
            if (selected_now != null && selected_now != selected_with_cards) chosen = selected_now;
            if (chosen != null && owner.has_card_summary((!) chosen)) picked = chosen;
            return true;
        } catch (Error e) {
            if (owner.project_cards_loading_status_id != 0) {
                owner.scheduler.cancel(owner.project_cards_loading_status_id);
                owner.project_cards_loading_status_id = 0;
            }
            var latest_selected = owner.project_selection.get_selected_item() as Project;
            if (latest_selected == null || latest_selected.project_id != requested_project_id) {
                return false;
            }
            if (allow_retry && (yield owner.backend_session_controller.try_reconnect_after_transport_error(e))) {
                return yield load_cards(selected_at_start, false, out picked);
            }
            owner.error_reported("Failed to load cards", e.message);
            return false;
        }
    }
}

}
