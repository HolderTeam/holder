namespace HolderLinux {

internal class MainCardLoadController : Object {
    private MainController owner; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field declaration-only coverage artifact

    // The card whose last load failed, until another load starts.
    internal string? failed_card_id { get; private set; default = null; }

    public MainCardLoadController(MainController owner) {
        this.owner = owner;
    }

    public async void load_card_by_id(string requested_card_id, bool allow_retry = true) {
        // Cards are listed for the selected project, so a card to load is one of its cards.
        var project_id = owner.selected_project_id();
        if (owner.api == null || project_id == null) {
            return;
        }

        failed_card_id = null;
        if (owner.card_loading_status_id != 0) {
            owner.scheduler.cancel(owner.card_loading_status_id);
            owner.card_loading_status_id = 0;
        }
        owner.card_loading_status_id = owner.scheduler.schedule_once(MainController.LOADING_STATUS_DEBOUNCE_MS, () => {
            owner.card_loading_status_id = 0;
            if (owner.selected_card_id() == requested_card_id) {
                owner.status_changed("Loading card...");
            }
            return Source.REMOVE;
        });
        try {
            var card = yield owner.api.get_card((!) project_id, requested_card_id);
            if (owner.card_loading_status_id != 0) {
                owner.scheduler.cancel(owner.card_loading_status_id);
                owner.card_loading_status_id = 0;
            }
            if (owner.selected_card_id() != requested_card_id) {
                return;
            }
            open_loaded_card(card);
            owner.show_editor_requested();
        } catch (Error e) {
            if (owner.card_loading_status_id != 0) {
                owner.scheduler.cancel(owner.card_loading_status_id);
                owner.card_loading_status_id = 0;
            }
            if (owner.selected_card_id() != requested_card_id) {
                return;
            }
            if (allow_retry && (yield owner.backend_session_controller.try_reconnect_after_transport_error(e))) {
                yield load_card_by_id(requested_card_id, false);
                return;
            }
            failed_card_id = requested_card_id;
            leave_previous_card(requested_card_id);
            if (e is ApiError.KEY_MISSING || e is ApiError.KEYRING_UNAVAILABLE) {
                owner.status_changed("This project is locked.");
                owner.key_refused((!) project_id, e);
                return;
            }
            owner.status_changed("Failed to load card.");
            owner.error_reported("Failed to load card", e.message);
        }
    }

    // The selected card couldn't be loaded, but a pull may have repaired it. If not, that has been
    // said already.
    public async void retry_failed_card() {
        var api = owner.api;
        var project_id = owner.selected_project_id();
        var card_id = owner.selected_card_id();
        if (api == null || project_id == null || card_id == null || failed_card_id != card_id
            || owner.current_card != null) {
            return;
        }
        CardDetail card;
        try {
            card = yield ((!) api).get_card((!) project_id, (!) card_id);
        } catch (Error e) {
            return;
        }
        // Another load may have started or opened it meanwhile, and it may have been typed into.
        if (owner.api != api || owner.selected_project_id() != project_id
            || owner.selected_card_id() != card_id || failed_card_id != card_id
            || owner.current_card != null) {
            return;
        }
        failed_card_id = null;
        open_loaded_card(card);
    }

    private void open_loaded_card(CardDetail card) {
        owner.current_card = card;
        owner.card_opened(card.project_id);
        owner.set_loaded_card_editor_state(card);
        owner.inspect_recovery_draft(card);
        owner.window_title_changed(card.title);
        owner.status_changed("Loaded %s".printf(card.title));
    }

    // The selected card didn't load, so don't leave another one open to type into. Text of it that
    // couldn't be saved stays: this may be the only copy.
    private void leave_previous_card(string requested_card_id) {
        var previous = owner.current_card;
        if (previous == null || ((!) previous).card_id == requested_card_id
            || owner.has_unsaved_editor_changes()) {
            return;
        }
        owner.current_card = null;
        owner.set_editor_view_state("This card could not be loaded.", false);
        if (owner.current_project != null) owner.window_title_changed(((!) owner.current_project).label);
    }
}

}
