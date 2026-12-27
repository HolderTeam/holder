namespace HolderLinux {

internal class WindowInternalLinkNavigator : Object {
    private InternalLinkController internal_link_controller;
    private EditorNavigationResolver resolver;
    private IUriLauncher uri_launcher;
    private GtkSource.Buffer editor_buffer;
    private GtkSource.View editor_view;
    private MainController controller;
    private SelectionIntentOrchestrator selection_intent_orchestrator;
    private CardActionDialogAdapter card_action_dialog_adapter;
    private ToolboxPane toolbox;
    private WorkspacePane workspace;
    private Adw.ToastOverlay toast_overlay;
    private uint navigation_serial = 0;

    public signal void resource_preview_requested(string resource_id);

    public WindowInternalLinkNavigator(InternalLinkController internal_link_controller,
                                       TagNavigationController tag_navigation_controller,
                                       GtkSource.Buffer editor_buffer,
                                       GtkSource.View editor_view,
                                       MainController controller,
                                       SelectionIntentOrchestrator selection_intent_orchestrator,
                                       CardActionDialogAdapter card_action_dialog_adapter,
                                       ToolboxPane toolbox,
                                       WorkspacePane workspace,
                                       Adw.ToastOverlay toast_overlay,
                                       MarkdownLinkController? markdown_link_controller = null,
                                       MarkdownResourceImageController? resource_image_controller = null,
                                       IUriLauncher? uri_launcher = null) {
        this.internal_link_controller = internal_link_controller;
        this.resolver = new EditorNavigationResolver(
            internal_link_controller,
            tag_navigation_controller,
            markdown_link_controller ?? new MarkdownLinkController(),
            resource_image_controller ?? new MarkdownResourceImageController()
        );
        this.uri_launcher = uri_launcher ?? new AppInfoUriLauncher();
        this.editor_buffer = editor_buffer;
        this.editor_view = editor_view;
        this.controller = controller;
        this.selection_intent_orchestrator = selection_intent_orchestrator;
        this.card_action_dialog_adapter = card_action_dialog_adapter;
        this.toolbox = toolbox;
        this.workspace = workspace;
        this.toast_overlay = toast_overlay;
        workspace.ai_panel.card_requested.connect(open_assistant_reference);
    }

    public void refresh_connections_from_editor() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var text = editor_buffer.get_text(start, end, false);
        var links = internal_link_controller.extract_internal_links(text);
        toolbox.set_connections_internal_links(links);
    }

    public bool handle_click(Gtk.GestureClick gesture, int n_press, double x, double y) {
        var sequence = gesture.get_current_sequence();
        var event = gesture.get_last_event(sequence);
        if (event == null) {
            return false;
        }
        // GTK 4 cannot synthesize a pointer event, so only a real click reaches the lines below;
        // navigate_at_point, which does the work, is tested directly.
        var ctrl_held = (event.get_modifier_state() & Gdk.ModifierType.CONTROL_MASK) != 0; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
        if (!navigate_at_point(n_press, ctrl_held, x, y)) { // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
            return false; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
        }
        gesture.set_state(Gtk.EventSequenceState.CLAIMED); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
        return true; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
    }

    // A click at (x, y) in the editor view's coordinates: navigates when it is a Ctrl+click on
    // something that leads somewhere.
    internal bool navigate_at_point(int n_press, bool ctrl_held, double x, double y) {
        if (!EditorNavigationResolver.is_navigation_click(n_press, ctrl_held)) {
            return false;
        }

        int buffer_x;
        int buffer_y;
        editor_view.window_to_buffer_coords(
            Gtk.TextWindowType.WIDGET,
            (int) x,
            (int) y,
            out buffer_x,
            out buffer_y
        );
        Gtk.TextIter iter;
        if (!editor_view.get_iter_at_location(out iter, buffer_x, buffer_y)) {
            return false;
        }
        return navigate_at_iter(iter);
    }

    public bool handle_key(uint keyval, uint keycode, Gdk.ModifierType state) {
        var ctrl_held = (state & Gdk.ModifierType.CONTROL_MASK) != 0;
        if (!EditorNavigationResolver.is_navigation_key(keyval, ctrl_held)) {
            return false;
        }
        Gtk.TextIter cursor;
        editor_buffer.get_iter_at_mark(out cursor, editor_buffer.get_insert());
        return navigate_at_iter(cursor);
    }

    private bool is_current(uint serial, string project_id, string? source_card_id) {
        return serial == navigation_serial && controller.selected_project_id() == project_id &&
            controller.selected_card_id() == source_card_id && editor_view.get_root() != null;
    }

    private void open_assistant_reference(string target) {
        // Resolve locally and only on activation. A generated reference can be wrong.
        follow_card_reference.begin(target, ++navigation_serial, false);
    }

    private async void follow_card_reference(string target, uint serial, bool offer_creation = true) {
        var project_id = controller.selected_project_id();
        var source_card_id = controller.selected_card_id();
        var api = controller.get_api_client() as ICardReferenceApi;
        if (project_id == null || api == null) {
            toast_overlay.add_toast(new Adw.Toast("Could not open link. The project is unavailable."));
            return;
        }

        try {
            var resolution = yield api.resolve_card_reference(project_id, target);
            if (!is_current(serial, project_id, source_card_id)) {
                return;
            }
            var candidates = resolution.candidates;
            if (candidates.is_empty) {
                toast_overlay.add_toast(new Adw.Toast("No card matches [[%s]].".printf(target)) { use_markup = false });
                if (!offer_creation) return;
                card_action_dialog_adapter.confirm_create_linked_card(target, () => {
                    if (is_current(serial, (!) project_id, source_card_id)) {
                        controller.create_card_with_title.begin(target);
                    }
                });
            } else if (candidates.size == 1) {
                yield open_linked_card(api, project_id, candidates[0].card_id, serial, source_card_id);
            } else {
                yield choose_linked_card(api, project_id, target, (!) resolution.match_kind, serial, source_card_id);
            }
        } catch (Error error) {
            if (is_current(serial, project_id, source_card_id)) {
                toast_overlay.add_toast(new Adw.Toast(EditorNavigationResolver.launch_failure_message(error.message)) { use_markup = false });
            }
        }
    }

    private async void choose_linked_card(ICardReferenceApi api, string project_id, string target,
                                           string match_kind, uint serial, string? source_card_id) throws Error {
        var pages = new Gee.ArrayList<CardReferenceCandidatePage>();
        int index = 0;
        while (is_current(serial, project_id, source_card_id)) {
            if (index == pages.size) {
                int offset = index == 0 ? 0 : pages[index - 1].next_offset;
                var page = yield api.list_card_reference_candidates(project_id, target, match_kind, offset);
                if (!is_current(serial, project_id, source_card_id)) {
                    return;
                }
                if (page.next_offset != 0 && page.next_offset <= offset) {
                    throw new ApiError.PROTOCOL("Card reference candidate offset did not advance.");
                }
                pages.add(page);
            }
            var page = pages[index];
            var response = yield card_action_dialog_adapter.choose_linked_card(
                target, page.candidates, index > 0, page.next_offset != 0
            );
            switch (response) {
                case "cancel":
                    return;
                case "previous-page":
                    index--;
                    break;
                case "next-page":
                    index++;
                    break;
                default:
                    yield open_linked_card(api, project_id, response, serial, source_card_id);
                    return;
            }
        }
    }

    private async void open_linked_card(ICardReferenceApi api, string project_id, string card_id,
                                        uint serial, string? source_card_id) {
        if (!is_current(serial, project_id, source_card_id)) {
            return;
        }
        try {
            // A valid link can point beyond the cards shown in the recent list.
            if (!controller.has_card_summary(card_id)) {
                var card = yield api.get_card_metadata(project_id, card_id);
                if (!is_current(serial, project_id, source_card_id)) {
                    return;
                }
                controller.add_card_summary(card);
            }
            yield selection_intent_orchestrator.open_card_with_transition(card_id, "tool-card-open");
        } catch (Error error) {
            if (is_current(serial, project_id, source_card_id)) {
                toast_overlay.add_toast(new Adw.Toast(EditorNavigationResolver.launch_failure_message(error.message)) { use_markup = false });
            }
        }
    }

    private bool navigate_at_iter(Gtk.TextIter iter) {
        Gtk.TextIter line_start = iter;
        line_start.set_line_offset(0);
        Gtk.TextIter line_end = line_start;
        line_end.forward_to_line_end();
        var line_text = editor_buffer.get_text(line_start, line_end, false);
        var line_byte_offset = editor_buffer.get_text(line_start, iter, false).length;

        Gtk.TextIter document_start;
        Gtk.TextIter document_end;
        editor_buffer.get_bounds(out document_start, out document_end);
        var editor_text = editor_buffer.get_text(document_start, document_end, false);
        var document_byte_offset = editor_buffer.get_text(document_start, iter, false).length;

        var current_card = controller.get_current_card();
        CardTagOccurrence[]? tag_occurrences = null;
        if (current_card != null) {
            tag_occurrences = current_card.tag_occurrences;
        }

        var result = resolver.resolve(
            editor_text,
            document_byte_offset,
            line_text,
            line_byte_offset,
            controller.has_unsaved_editor_changes(),
            tag_occurrences
        );
        if (result.kind != EditorNavigationKind.NONE) {
            navigation_serial++;
        }
        switch (result.kind) {
            case EditorNavigationKind.CARD_REFERENCE:
                follow_card_reference.begin((!) result.payload, navigation_serial);
                return true;
            case EditorNavigationKind.RESOURCE_PREVIEW:
                resource_preview_requested((!) result.payload);
                return true;
            case EditorNavigationKind.SHOW_TAG:
                workspace.show_tag((!) result.payload);
                return true;
            case EditorNavigationKind.OPEN_URI:
                try {
                    uri_launcher.launch((!) result.payload);
                } catch (Error e) {
                    toast_overlay.add_toast(
                        new Adw.Toast(EditorNavigationResolver.launch_failure_message(e.message)) { use_markup = false }
                    );
                }
                return true;
            default:
                return false;
        }
    }
}

}
