namespace HolderLinux {

public class WorkspacePane : Object {
    // Enough for a few words a line.
    private const int MIN_CARD_WIDTH = 240;
    // The width of a divider.
    private const int HANDLE_ROOM = 6;

    private Gtk.Label title_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton explorer_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton search_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton editor_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal PanelMenu panel_menu = new PanelMenu();
    internal GLib.Menu terminal_menu; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal CardBar card_bar { get; private set; }
    private Gtk.ToggleButton asset_preview_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton card_details_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton ai_toggle_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label save_state_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Revealer message_revealer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // Below everything else, for one quiet line.
    public Gtk.Box footer { get; private set; }
    private Gtk.Label message_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button troubleshooting_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box search_row; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal Gtk.Revealer find_revealer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box replace_row; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Entry find_entry; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Entry replace_entry; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Paned content_paned; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // The card, and the panels about it.
    private Gtk.Paned card_split; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // The preview and Card Details, side by side or one above the other.
    private Gtk.Paned card_panels; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SizeReporter panels_area; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // The width of what is between the card and the Intelligence panel.
    private int beside_card = 0;
    // How much of a shared column the preview gets.
    private double preview_share = 0.5;
    private bool arranging = false;
    private uint arrange_idle_id = 0;
    private Gtk.TextTag validated_tag_style; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private TagHighlightingController tag_highlighting_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private MarkdownEditingController markdown_editing_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private PanelWidthTracker ai_panel_width = new PanelWidthTracker(WorkspacePanel.AI_PANEL);
    private bool ai_panel_visible = false;
    private PanelWidthTracker asset_preview_width = new PanelWidthTracker(WorkspacePanel.ASSET_PREVIEW);
    private bool asset_preview_visible = false;
    private PanelWidthTracker card_details_width = new PanelWidthTracker(WorkspacePanel.CARD_DETAILS);
    public Gtk.Widget widget { get; private set; }
    public GtkSource.Buffer editor_buffer { get; private set; }
    public GtkSource.View editor_view { get; private set; }
    private Gtk.Label ai_credit = new Gtk.Label("Written by AI") {
        xalign = 0, margin_start = 12, margin_top = 4, margin_bottom = 4, visible = false
    };

    public void show_ai_credit(bool credit) {
        ai_credit.visible = credit;
    }
    public EditorSpellcheckController editor_spellcheck { get; private set; }
    public Gtk.SearchEntry search_entry { get; private set; }
    public Gtk.Stack content_stack { get; private set; }
    internal LockedPage locked_page { get; private set; default = new LockedPage(); }
    private ProjectLock project_lock = ProjectLock.NONE;
    public Gtk.Label search_summary_label { get; private set; }
    public Gtk.SingleSelection search_selection { get; private set; }
    public Gtk.ListView search_list { get; private set; }
    public Gtk.Paned ai_split { get; private set; }
    public AiPanel ai_panel { get; private set; }
    internal LanguagesSettings languages { get; private set; default = new LanguagesSettings(); }
    internal ScriptsSettings scripts { get; private set; default = new ScriptsSettings(); }
    public AssetPreviewPane asset_preview { get; private set; }
    public InlineResourceImageRenderer inline_resource_images { get; private set; }
    public ToolboxPane toolbox { get; private set; }
    // Which of the project's places is on show, instead of the card or above it.
    public string? open_place { get; private set; default = null; }
    // The card is on show under the place.
    private string? waiting_place = null;
    public bool card_in_view { get; private set; default = false; }
    // Asked for, though it also needs a window tall enough.
    public bool place_pinned { get; set; default = false; }
    // How much of the height the place gets.
    public double place_share { get; set; default = 0.5; }
    private Gtk.Paned place_split; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SizeReporter place_area; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private int place_area_height = 0;
    private bool placing_card = false;

    public signal void place_changed();

    public signal void refresh_requested();
    public signal void new_project_requested();
    public signal void new_card_requested();
    public signal void explorer_panel_toggled(bool visible);
    public signal void ai_panel_toggled(bool visible);
    public signal void asset_preview_toggled(bool visible);
    public signal void troubleshooting_requested();
    internal signal void said(string message);
    public signal void search_activated();
    public signal void search_changed();
    public signal void search_cleared();
    public signal void search_focus_results_requested();
    public signal void search_result_activated(uint position);
    public signal void find_next_requested();
    public signal void replace_requested();
    public signal void replace_all_requested();
    public signal void file_dropped(File file, Gtk.TextMark insertion_mark);
    internal signal void automatic_translation_settings_changed();

    public WorkspacePane(GLib.ListModel search_model) {
        markdown_editing_controller = new MarkdownEditingController();
        widget = build_ui(search_model);
    }

    public void set_window_title_text(string title_text) {
        title_label.set_text(title_text);
        title_label.set_tooltip_text(title_text);
    }

    public void set_save_state_text(string text) {
        if (text == null || text.strip().length == 0) {
            save_state_label.set_text("");
            save_state_label.set_visible(false);
            return;
        }
        save_state_label.set_text(text);
        save_state_label.set_visible(true);
    }

    public void set_app_message(string? text) {
        if (text == null || text.strip().length == 0) {
            message_label.set_text("");
            troubleshooting_btn.set_visible(false);
            message_revealer.set_reveal_child(false);
            return;
        }
        message_label.set_text(text);
        troubleshooting_btn.set_visible(true);
        message_revealer.set_reveal_child(true);
    }

    public void set_editor_state(string text, bool editable) {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var current_text = editor_buffer.get_text(start, end, false);
        if (current_text != text) {
            inline_resource_images.replace_buffer_text(text);
        }
        if (editor_view.get_editable() != editable) {
            editor_view.set_editable(editable);
        }
    }

    public void merge_editor_text(string text) {
        EditorTextMerger.apply(editor_buffer, text);
    }

    public bool tidy_editor_text(string canonical_text) {
        return EditorWhitespaceCleaner.apply(editor_buffer, canonical_text);
    }

    public void insert_resource_image_markdown(Gtk.TextMark insertion_mark,
                                               string filename,
                                               string resource_id) {
        if (insertion_mark.get_deleted()) {
            return;
        }
        Gtk.TextIter iter;
        editor_buffer.get_iter_at_mark(out iter, insertion_mark);
        var markdown = MarkdownResourceImageController.markdown_for_file(filename, resource_id);
        var insertion = MarkdownResourceImageController.block_insertion(
            markdown,
            iter.starts_line(),
            iter.ends_line()
        );
        editor_buffer.begin_user_action();
        editor_buffer.insert(ref iter, insertion, -1);
        editor_buffer.delete_mark(insertion_mark);
        editor_buffer.end_user_action();
    }

    public void discard_file_drop_mark(Gtk.TextMark insertion_mark) {
        if (!insertion_mark.get_deleted()) {
            editor_buffer.delete_mark(insertion_mark);
        }
    }

    public void set_validated_tag_occurrences(CardTagOccurrence[] occurrences) {
        clear_validated_tag_highlights();
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var text = editor_buffer.get_text(start, end, false);
        validated_tag_style.set_priority(editor_buffer.get_tag_table().get_size() - 1);
        foreach (var range in tag_highlighting_controller.ranges_for(text, occurrences)) {
            Gtk.TextIter tag_start;
            Gtk.TextIter tag_end;
            editor_buffer.get_iter_at_offset(out tag_start, range.char_start);
            editor_buffer.get_iter_at_offset(out tag_end, range.char_end);
            editor_buffer.apply_tag(validated_tag_style, tag_start, tag_end);
        }
    }

    public void clear_validated_tag_highlights() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        editor_buffer.remove_tag(validated_tag_style, start, end);
    }

    // Shows one of the project's places instead of the card, or above it. Asked for again, the
    // Flowboard goes back to the top.
    public void show_place(string place_id, bool about_card = false) {
        waiting_place = null;
        var again = open_place == place_id;
        if (open_place == null) content_stack.set_visible_child_name(card_page());
        open_place = place_id;
        hide_find_replace_bar();
        editor_toggle_btn.set_active(true);
        toolbox.show_place(place_id, about_card || (place_id == "flowboard" && !again));
        arrange_place();
        place_changed();
    }

    public void leave_place() {
        forget_waiting_place();
        if (open_place == null) {
            return;
        }
        open_place = null;
        toolbox.show_place(null);
        arrange_place();
        place_changed();
    }

    private void on_place_area_resizing(int height) {
        var fitted = WorkspaceLayout.place_and_card_fit(place_area_height);
        place_area_height = height;
        if (card_in_view) place_card();
        if (fitted == WorkspaceLayout.place_and_card_fit(height)) return;
        // Showing or hiding the card needs another layout, which can't be asked for during this one.
        Idle.add(() => {
            var before = card_in_view;
            make_room_for_card();
            arrange_place();
            if (card_in_view != before) place_changed();
            return Source.REMOVE;
        });
    }

    // Somebody may be writing in the card, so it's the place that goes when there's no room for both.
    // It only steps aside: it's back as it was when there is, and what is open below stays too.
    private void make_room_for_card() {
        if (WorkspaceLayout.place_and_card_fit(place_area_height)) {
            if (waiting_place != null && open_place == null && place_pinned) {
                open_place = waiting_place;
                waiting_place = null;
            }
        } else if (card_in_view) {
            waiting_place = open_place;
            open_place = null;
        }
    }

    // Left for good, unlike one that waits for room.
    public void forget_waiting_place() {
        if (waiting_place == null) return;
        waiting_place = null;
        if (open_place == null) toolbox.show_place(null);
    }

    private void place_card() {
        placing_card = true;
        place_split.set_position(WorkspaceLayout.place_height(place_area_height, place_share));
        placing_card = false;
    }

    private void remember_place_share() {
        if (placing_card || place_area.laying_out || !card_in_view || place_area_height <= 0) return;
        place_share = ((double) place_split.get_position() / place_area_height).clamp(0.1, 0.9);
    }

    // What is only about a card has nothing to do beside a place, unless the card is there too.
    private void arrange_place() {
        var fits = WorkspaceLayout.place_and_card_fit(place_area_height);
        card_in_view = open_place != null && place_pinned && fits;
        toolbox.places.set_pinned(place_pinned, fits);
        toolbox.places.widget.set_visible(open_place != null);
        content_stack.set_visible(open_place == null ? editor_toggle_btn.get_active() : card_in_view);
        // With neither, the terminal gets all the room.
        place_area.set_visible(open_place != null || editor_toggle_btn.get_active());
        if (card_in_view) place_card();

        var on_card = open_place == null || card_in_view;
        editor_toggle_btn.set_visible(open_place == null);
        card_details_toggle_btn.set_visible(on_card);
        show_card_details(on_card && card_details_toggle_btn.get_active());
    }

    // Not with a project's overview or a page of help in the editor.
    public void set_card_open(bool open) {
        card_bar.set_visible(open);
    }

    // The card, and only the card unless both are in view.
    public void show_editor_mode() {
        if (open_place != null && !card_in_view) leave_place();
        content_stack.set_visible_child_name(card_page());
    }

    // Instead of the card, for as long as the project's cards can't be read.
    internal void show_lock(string project, ProjectLock why) {
        var was_locked = project_lock != ProjectLock.NONE;
        project_lock = why;
        if (why != ProjectLock.NONE) locked_page.show_lock(project, why);
        // Search results or a saved version stay until they are left.
        var shown = content_stack.get_visible_child_name();
        if (shown == "editor" || (was_locked && shown == "locked")) content_stack.set_visible_child_name(card_page());
    }

    private string card_page() {
        return project_lock == ProjectLock.NONE ? "editor" : "locked";
    }

    public void show_search_mode() {
        if (open_place != null && !card_in_view) leave_place();
        content_stack.set_visible_child_name("search");
    }

    // A saved version, where the card was. The text being edited waits behind it.
    public void show_version_mode() {
        editor_toggle_btn.set_active(true);
        content_stack.set_visible_child_name("version");
    }

    public bool is_showing_version() {
        return content_stack.get_visible_child_name() == "version";
    }

    public void toggle_terminal() {
        var focus = widget.get_root() != null ? ((!) widget.get_root()).get_focus() : null;
        // Chosen in the menu, the cursor is in there.
        var in_menu = focus != null && ((!) focus).get_ancestor(typeof(Gtk.Popover)) != null;
        set_terminal_visible(!is_terminal_visible(), in_menu);
    }

    public bool is_terminal_visible() {
        return toolbox.terminal_panel.widget.get_visible();
    }

    public void show_find_replace_bar(bool show_replace) {
        if (open_place != null) show_editor_mode();
        replace_row.set_visible(show_replace);
        find_revealer.set_reveal_child(true);
        find_entry.grab_focus();
        find_entry.select_region(0, -1);
    }

    public void toggle_find_replace_bar(bool show_replace) {
        if (find_revealer.get_reveal_child()) {
            hide_find_replace_bar();
            return;
        }
        show_find_replace_bar(show_replace);
    }

    public void hide_find_replace_bar() {
        find_revealer.set_reveal_child(false);
    }

    public string get_find_text() {
        return find_entry.get_text();
    }

    public string get_replace_text() {
        return replace_entry.get_text();
    }

    public void set_spell_check_enabled(bool enabled) {
        editor_spellcheck.set_enabled_preference(enabled);
    }

    public void set_terminal_visible(bool visible, bool cursor_to_card = false) {
        if (visible == is_terminal_visible()) return;
        var had_cursor = cursor_to_card || toolbox.terminal_panel.has_cursor();
        toolbox.terminal_panel.set_shown(visible);
        terminal_menu.remove_all();
        terminal_menu.append(visible ? "Hide Terminal" : "Terminal", "win.toggle-terminal");
        panel_menu.set_shown("terminal", visible);
        if (!visible) {
            if (had_cursor) editor_view.grab_focus();
        } else if (content_paned.get_position() <= 0) {
            apply_initial_terminal_position(true);
        }
    }

    public void set_card_details_visible(bool visible) {
        card_details_toggle_btn.set_active(visible);
    }

    public bool is_card_details_visible() {
        return card_details_toggle_btn.get_active();
    }

    private void show_card_details(bool visible) {
        toolbox.card_details.widget.set_visible(visible);
        toolbox.card_details.set_shown(visible);
        if (!visible && is_showing_version()) {
            show_editor_mode();
        }
        arrange_panels();
    }

    public void set_card_details_width(int width) {
        card_details_width.set_width(width);
    }

    public int get_card_details_width_for_persist() {
        return card_details_width.width_for_persist();
    }

    public void show_graph() {
        show_place("connections", true);
    }

    public void show_tag(string tag) {
        if (open_place != null) show_editor_mode();
        set_card_details_visible(true);
        toolbox.show_tag(tag);
    }

    public void set_ai_panel_visible(bool visible) {
        ai_panel_visible = visible;
        ai_panel.widget.set_visible(visible);
        arrange_panels();
    }

    internal void show_ai_assistant() {
        ai_toggle_btn.set_active(true);
        ai_panel.show_assistant();
    }

    public bool is_ai_panel_visible() {
        return ai_panel_visible;
    }

    public void set_ai_panel_width(int width) {
        ai_panel_width.set_width(width);
    }

    public int get_ai_panel_width_for_persist() {
        return ai_panel_width.width_for_persist();
    }

    public void set_asset_preview_visible(bool visible) {
        asset_preview_visible = visible;
        asset_preview.widget.set_visible(visible);
        if (asset_preview_toggle_btn.get_active() != visible) {
            asset_preview_toggle_btn.set_active(visible);
        }
        arrange_panels();
    }

    public bool is_asset_preview_visible() {
        return asset_preview_visible;
    }

    public void set_asset_preview_width(int width) {
        asset_preview_width.set_width(width);
    }

    public int get_asset_preview_width_for_persist() {
        return asset_preview_width.width_for_persist();
    }

    private void apply_initial_terminal_position(bool allow_defer) {
        var paned_height = content_paned.get_height();
        if (paned_height <= 0) {
            if (allow_defer) {
                Idle.add(() => {
                    apply_initial_terminal_position(false);
                    return Source.REMOVE;
                });
            }
            return;
        }

        content_paned.set_position(WorkspaceLayout.initial_terminal_position(
            paned_height,
            content_paned.min_position,
            content_paned.max_position
        ));
    }

    // Closing one panel or opening another moves the rest, so they are always placed together.
    private void arrange_panels() {
        arrange_panels_in(ai_split.get_width(), ai_split.get_height());
    }

    private void arrange_panels_in(int width, int height) {
        if (width <= 0) {
            return; // Not on screen yet: the first layout asks again.
        }
        var details_on = toolbox.card_details.widget.get_visible();
        var preview_on = asset_preview.widget.get_visible();
        int card_least;
        content_paned.measure(Gtk.Orientation.HORIZONTAL, -1, out card_least, null, null, null);
        var plan = WorkspaceLayout.plan_side_panels(
            width,
            card_least,
            details_on ? card_details_width.wanted_width(width) : 0,
            preview_on ? asset_preview_width.wanted_width(width) : 0,
            ai_panel_visible ? ai_panel_width.wanted_width(width) : 0
        );
        if (plan.stacked == panels_side_by_side() && panels_area.laying_out) {
            // Turning them needs another layout, which can't be asked for during this one.
            if (arrange_idle_id == 0) {
                arrange_idle_id = Idle.add(() => {
                    arrange_idle_id = 0;
                    arrange_panels();
                    return Source.REMOVE;
                });
            }
            return;
        }
        arranging = true;
        card_panels.set_visible(details_on || preview_on);
        card_panels.set_orientation(plan.stacked ? Gtk.Orientation.VERTICAL : Gtk.Orientation.HORIZONTAL);
        ai_split.set_position(width - plan.ai);
        beside_card = plan.beside_card();
        card_split.set_position(width - plan.ai - beside_card);
        card_panels.set_position(plan.stacked ? (int) (height * preview_share) : plan.preview - HANDLE_ROOM);
        arranging = false;
    }

    private bool panels_side_by_side() {
        return card_panels.get_orientation() == Gtk.Orientation.HORIZONTAL;
    }

    private bool both_card_panels_open() {
        return toolbox.card_details.widget.get_visible() && asset_preview.widget.get_visible();
    }

    private bool divider_was_dragged() {
        return !arranging && !panels_area.laying_out;
    }

    // Each width counts the divider before the panel.
    private void remember_ai_panel() {
        if (!divider_was_dragged() || !ai_panel_visible) {
            return;
        }
        ai_panel_width.on_dragged_to(ai_split.get_width() - ai_split.get_position());
        // The card gives way, not the panels beside it.
        arranging = true;
        card_split.set_position(int.max(0, ai_split.get_position() - beside_card));
        arranging = false;
    }

    private void remember_beside_card() {
        if (!divider_was_dragged() || !card_panels.get_visible()) {
            return;
        }
        var column = card_split.get_width() - card_split.get_position();
        if (both_card_panels_open() && panels_side_by_side()) {
            // The preview is next to the card, so it takes the change.
            var preview = card_panels.get_position() + column - beside_card;
            asset_preview_width.on_dragged_to(preview + HANDLE_ROOM);
            arranging = true;
            card_panels.set_position(int.max(0, preview));
            arranging = false;
        } else {
            if (toolbox.card_details.widget.get_visible()) {
                card_details_width.on_dragged_to(column);
            } else {
                asset_preview_width.on_dragged_to(column);
            }
        }
        beside_card = column;
    }

    private void remember_between_panels() {
        if (!divider_was_dragged() || !both_card_panels_open()) {
            return;
        }
        var position = card_panels.get_position();
        if (panels_side_by_side()) {
            asset_preview_width.on_dragged_to(position + HANDLE_ROOM);
            card_details_width.on_dragged_to(card_panels.get_width() - position);
        } else if (card_panels.get_height() > 0) {
            preview_share = (double) position / card_panels.get_height();
        }
    }

    private void maybe_move_cursor_for_context_menu(Gtk.GestureClick click, int n_press, double x, double y) {
        var sequence = click.get_current_sequence();
        var event = click.get_last_event(sequence);
        if (event == null) {
            return;
        }
        // GTK 4 cannot synthesize a pointer event, so only a real click reaches this line;
        // move_cursor_for_context_click, which does the work, is tested directly.
        move_cursor_for_context_click(n_press, event.triggers_context_menu(), x, y); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: needs a real pointer event
    }

    // A press at (x, y) in the editor view's coordinates. A single press that opens the context
    // menu moves the cursor there first, unless text is selected, so the menu acts on that spot.
    internal void move_cursor_for_context_click(int n_press, bool triggers_context_menu, double x, double y) {
        if (n_press != 1 || !triggers_context_menu) {
            return;
        }

        Gtk.TextIter selection_begin;
        Gtk.TextIter selection_end;
        if (editor_buffer.get_selection_bounds(out selection_begin, out selection_end)) {
            return;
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
            return;
        }

        editor_buffer.select_range(iter, iter);
    }

    private Gtk.Widget build_ui(GLib.ListModel search_model) {
        var outer = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);

        var header = new Adw.HeaderBar();
        title_label = new Gtk.Label("Editor") { ellipsize = Pango.EllipsizeMode.END };
        save_state_label = new Gtk.Label("");
        save_state_label.add_css_class("caption");
        save_state_label.add_css_class("dim-label");
        save_state_label.set_visible(false);
        var title_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        title_box.append(title_label);
        title_box.append(save_state_label);
        header.set_title_widget(title_box);

        var refresh_btn = new Gtk.Button.from_icon_name("view-refresh-symbolic");
        refresh_btn.set_tooltip_text("Refresh projects and cards");
        refresh_btn.clicked.connect(() => {
            refresh_requested();
        });

        var new_project_btn = new Gtk.Button.from_icon_name("folder-new-symbolic");
        new_project_btn.set_tooltip_text("Create a new project");
        new_project_btn.clicked.connect(() => {
            new_project_requested();
        });

        var new_card_btn = new Gtk.Button.from_icon_name("list-add-symbolic");
        new_card_btn.set_tooltip_text("Create a new card");
        new_card_btn.clicked.connect(() => {
            new_card_requested();
        });

        explorer_toggle_btn = new Gtk.ToggleButton();
        explorer_toggle_btn.set_icon_name("sidebar-show-symbolic");
        explorer_toggle_btn.set_tooltip_text("Toggle explorer panel");
        explorer_toggle_btn.set_active(true);
        explorer_toggle_btn.toggled.connect(() => {
            explorer_panel_toggled(explorer_toggle_btn.get_active());
        });

        search_toggle_btn = new Gtk.ToggleButton();
        search_toggle_btn.set_icon_name("system-search-symbolic");
        search_toggle_btn.set_tooltip_text("Toggle search panel");
        search_toggle_btn.set_active(true);
        search_toggle_btn.toggled.connect(() => {
            if (search_row != null) {
                search_row.set_visible(search_toggle_btn.get_active());
            }
        });

        editor_toggle_btn = new Gtk.ToggleButton();
        editor_toggle_btn.set_icon_name("document-edit-symbolic");
        editor_toggle_btn.set_tooltip_text("Toggle card editor");
        editor_toggle_btn.set_active(true);
        editor_toggle_btn.toggled.connect(() => {
            if (place_area != null) {
                arrange_place();
            }
        });

        ai_toggle_btn = new Gtk.ToggleButton();
        ai_toggle_btn.set_icon_name("holder-intelligence-symbolic");
        ai_toggle_btn.set_tooltip_text("Toggle Intelligence panel");
        ai_toggle_btn.toggled.connect(() => {
            ai_panel_toggled(ai_toggle_btn.get_active());
        });

        asset_preview_toggle_btn = new Gtk.ToggleButton();
        asset_preview_toggle_btn.set_icon_name("image-x-generic-symbolic");
        asset_preview_toggle_btn.set_tooltip_text("Toggle Asset Preview");
        asset_preview_toggle_btn.toggled.connect(() => {
            asset_preview_toggled(asset_preview_toggle_btn.get_active());
        });

        card_details_toggle_btn = new Gtk.ToggleButton();
        card_details_toggle_btn.set_icon_name("sidebar-show-right-symbolic");
        card_details_toggle_btn.set_tooltip_text("Card Details: links, tags and history");
        card_details_toggle_btn.update_property(Gtk.AccessibleProperty.LABEL, "Card Details", -1);
        card_details_toggle_btn.toggled.connect(() => {
            show_card_details((open_place == null || card_in_view) && card_details_toggle_btn.get_active());
        });

        var card_menu = new GLib.Menu();
        var card_text_section = new GLib.Menu();
        card_text_section.append("Find and Replace", "win.find-replace");
        card_text_section.append("Print…", "win.print");
        card_text_section.append("Send by Email…", "win.email-card");
        var card_place_section = new GLib.Menu();
        card_place_section.append("Move to Another Project…", "win.move-card-to-project");
        card_place_section.append("Move to Trash", "win.move-selected-card-to-trash");
        card_menu.append_section(null, card_text_section);
        card_menu.append_section(null, card_place_section);
        card_bar = new CardBar(card_menu) { visible = false };
        card_bar.format_requested.connect((keyval, modifiers) => {
            handle_markdown_key(keyval, modifiers);
            editor_view.grab_focus();
        });

        var main_menu = new GLib.Menu();
        var project_section = new GLib.Menu();
        project_section.append("Open Shared Project…", "win.open-shared-project");
        terminal_menu = new GLib.Menu();
        terminal_menu.append("Terminal", "win.toggle-terminal");
        var app_section = new GLib.Menu();
        app_section.append("Preferences", "win.show-preferences");
        app_section.append("About Holder", "win.show-about");
        main_menu.append_section(null, project_section);
        main_menu.append_section(null, terminal_menu);
        main_menu.append_section(null, app_section);

        var main_menu_btn = new Gtk.MenuButton();
        main_menu_btn.set_icon_name("open-menu-symbolic");
        main_menu_btn.set_tooltip_text("Open app menu");
        main_menu_btn.set_menu_model(main_menu);
        // A Mac has all of it in the menu bar (data/mac-menus.ui).
        main_menu_btn.visible = PLATFORM != "darwin";

        // So these two, which aren't needed often, have no button there.
        refresh_btn.visible = new_project_btn.visible = PLATFORM != "darwin";

        panel_menu.add("sidebar", "Sidebar", explorer_toggle_btn);
        panel_menu.add("search", "Search", search_toggle_btn);
        panel_menu.add("editor", "Editor", editor_toggle_btn);
        panel_menu.add("card-details", "Card Details", card_details_toggle_btn);
        panel_menu.add("asset-preview", "Asset Preview", asset_preview_toggle_btn);
        panel_menu.add("assistant", "Assistant", ai_toggle_btn);
        panel_menu.add("terminal", "Terminal");

        header.pack_start(refresh_btn);
        header.pack_end(main_menu_btn);
        header.pack_end(ai_toggle_btn);
        header.pack_end(card_details_toggle_btn);
        header.pack_end(asset_preview_toggle_btn);
        header.pack_end(editor_toggle_btn);
        header.pack_end(search_toggle_btn);
        header.pack_end(explorer_toggle_btn);
        header.pack_end(new_project_btn);
        header.pack_end(new_card_btn);
        outer.append(header);

        message_revealer = new Gtk.Revealer();
        message_revealer.set_transition_type(Gtk.RevealerTransitionType.SLIDE_DOWN);
        message_revealer.set_reveal_child(false);

        var message_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        message_box.set_margin_top(6);
        message_box.set_margin_bottom(0);
        message_box.set_margin_start(8);
        message_box.set_margin_end(8);
        message_box.add_css_class("card");

        message_label = new Gtk.Label("") { xalign = 0.0f };
        message_label.set_wrap(true);
        message_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        message_label.set_hexpand(true);
        message_label.set_margin_top(10);
        message_label.set_margin_bottom(10);
        message_label.set_margin_start(12);
        message_label.set_margin_end(12);
        message_box.append(message_label);

        troubleshooting_btn = new Gtk.Button.with_label("Troubleshooting");
        troubleshooting_btn.set_halign(Gtk.Align.END);
        troubleshooting_btn.set_valign(Gtk.Align.CENTER);
        troubleshooting_btn.set_margin_top(8);
        troubleshooting_btn.set_margin_bottom(8);
        troubleshooting_btn.set_margin_end(8);
        troubleshooting_btn.set_visible(false);
        troubleshooting_btn.clicked.connect(() => {
            troubleshooting_requested();
        });
        message_box.append(troubleshooting_btn);

        message_revealer.set_child(message_box);
        outer.append(message_revealer);

        search_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        search_row.set_margin_top(8);
        search_row.set_margin_bottom(8);
        search_row.set_margin_start(8);
        search_row.set_margin_end(8);
        search_row.set_visible(search_toggle_btn.get_active());

        search_entry = new Gtk.SearchEntry();
        search_entry.set_placeholder_text("Search cards in current project...");
        search_entry.set_hexpand(true);
        search_entry.activate.connect(() => {
            search_activated();
        });
        search_entry.search_changed.connect(() => {
            search_changed();
        });

        var search_key = new Gtk.EventControllerKey();
        search_key.key_pressed.connect((keyval, keycode, state) => {
            if (keyval == Gdk.Key.Down) {
                search_focus_results_requested();
                return true;
            }
            return false;
        });
        search_entry.add_controller(search_key);

        var clear_search_btn = new Gtk.Button.from_icon_name("edit-clear-symbolic");
        clear_search_btn.set_tooltip_text("Clear search");
        clear_search_btn.clicked.connect(() => {
            search_cleared();
        });

        search_row.append(search_entry);
        search_row.append(clear_search_btn);
        outer.append(search_row);

        find_revealer = build_find_replace_revealer();
        outer.append(find_revealer);

        editor_buffer = new GtkSource.Buffer(null);
        editor_buffer.set_highlight_matching_brackets(true);
        MarkdownHighlighting.apply(editor_buffer);
        CodeBlockColours.attach(editor_buffer);

        tag_highlighting_controller = new TagHighlightingController();
        validated_tag_style = new Gtk.TextTag("holder-validated-tag");
        editor_buffer.get_tag_table().add(validated_tag_style);
        configure_validated_tag_style();
        editor_buffer.notify["style-scheme"].connect(() => {
            configure_validated_tag_style();
        });

        editor_view = new GtkSource.View.with_buffer(editor_buffer);
        editor_view.set_top_margin(2);
        WindowsMonospace.apply(editor_view);
        editor_view.set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        editor_view.set_show_line_numbers(true);
        editor_view.set_vexpand(true);
        editor_view.set_hexpand(true);
        inline_resource_images = new InlineResourceImageRenderer(editor_buffer, editor_view);
        editor_spellcheck = new EditorSpellcheckController(editor_buffer, editor_view);
        inline_resource_images.buffer_mutation_started.connect(() => {
            editor_spellcheck.prepare_buffer_mutation();
        });
        inline_resource_images.buffer_mutation_finished.connect((has_inline_images) => {
            editor_spellcheck.finish_buffer_mutation(has_inline_images);
        });

        var file_drop = new Gtk.DropTarget(typeof(Gdk.FileList), Gdk.DragAction.COPY);
        file_drop.drop.connect((value, x, y) => {
            var dropped = (Gdk.FileList?) value.get_boxed();
            if (dropped == null) {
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
            Gtk.TextIter drop_iter;
            if (!editor_view.get_iter_at_location(out drop_iter, buffer_x, buffer_y)) {
                editor_buffer.get_iter_at_mark(out drop_iter, editor_buffer.get_insert());
            }
            bool accepted = false;
            foreach (var file in dropped.get_files()) {
                var insertion_mark = editor_buffer.create_mark(null, drop_iter, false);
                file_dropped(file, insertion_mark);
                accepted = true;
            }
            return accepted;
        });
        editor_view.add_controller(file_drop);

        var markdown_keys = new Gtk.EventControllerKey();
        markdown_keys.key_pressed.connect((keyval, keycode, state) => {
            return handle_markdown_key(keyval, state);
        });
        editor_view.add_controller(markdown_keys);

        var context_click = new Gtk.GestureClick();
        context_click.set_button(0);
        context_click.pressed.connect((n_press, x, y) => {
            maybe_move_cursor_for_context_menu(context_click, n_press, x, y);
        });
        editor_view.add_controller(context_click);

        var editor_scroll = new Gtk.ScrolledWindow();
        editor_scroll.set_child(editor_view);
        editor_scroll.set_vexpand(true);

        editor_view.bind_property("editable", card_bar, "can-format", BindingFlags.SYNC_CREATE);

        var search_page = build_search_page(search_model);

        content_stack = new Gtk.Stack();
        content_stack.set_vexpand(true);
        content_stack.set_hexpand(true);
        // A page that isn't on show must not keep the card wide or tall.
        content_stack.set_hhomogeneous(false);
        content_stack.set_vhomogeneous(false);
        content_stack.set_size_request(MIN_CARD_WIDTH, -1);
        // Keep attribution with the live card, outside the editable and copied text.
        var editor_page = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        ai_credit.add_css_class("caption");
        ai_credit.add_css_class("dim-label");
        editor_page.append(card_bar);
        editor_page.append(ai_credit);
        editor_page.append(editor_scroll);
        content_stack.add_named(editor_page, "editor");
        content_stack.add_named(search_page, "search");
        content_stack.add_named(locked_page.widget, "locked");
        content_stack.set_visible_child_name("editor");

        toolbox = new ToolboxPane();
        content_stack.add_named(build_version_page(), "version");
        toolbox.history_version_opened.connect(() => { show_version_mode(); });
        toolbox.places.pin_chosen.connect((pinned) => {
            place_pinned = pinned;
            if (pinned) {
                arrange_place();
                place_changed();
            } else {
                leave_place();
            }
        });
        toolbox.places.widget.set_size_request(MIN_CARD_WIDTH, -1);
        toolbox.places.widget.set_visible(false);
        place_split = new Gtk.Paned(Gtk.Orientation.VERTICAL) {
            start_child = toolbox.places.widget, end_child = content_stack,
            // GTK then leaves the divider where place_card put it.
            resize_start_child = false, resize_end_child = true,
            shrink_start_child = false, shrink_end_child = false,
            wide_handle = true
        };
        place_split.notify["position"].connect(() => { remember_place_share(); });
        place_area = new SizeReporter(place_split);
        place_area.resizing.connect((width, height) => { on_place_area_resizing(height); });
        toolbox.graph_requested.connect(() => { show_graph(); });
        toolbox.place_requested.connect((place_id) => { show_place(place_id); });
        toolbox.history_restore_succeeded.connect(() => { show_editor_mode(); });

        content_paned = new Gtk.Paned(Gtk.Orientation.VERTICAL);
        content_paned.set_start_child(place_area);
        content_paned.set_end_child(toolbox.terminal_panel.widget);
        content_paned.set_resize_start_child(true);
        content_paned.set_resize_end_child(false);
        content_paned.set_shrink_start_child(false);
        content_paned.set_shrink_end_child(true);
        content_paned.set_wide_handle(true);
        content_paned.set_vexpand(true);
        content_paned.set_hexpand(true);
        toolbox.terminal_panel.close_requested.connect((had_cursor) => { set_terminal_visible(false, had_cursor); });

        asset_preview = new AssetPreviewPane();
        asset_preview.close_requested.connect(() => {
            asset_preview_toggle_btn.set_active(false);
        });
        card_panels = new Gtk.Paned(Gtk.Orientation.HORIZONTAL);
        card_panels.set_start_child(new PanelHolder(asset_preview.widget));
        card_panels.set_end_child(new PanelHolder(toolbox.card_details.widget));
        // GTK then leaves the divider where arrange_panels put it.
        card_panels.set_resize_start_child(false);
        card_panels.set_resize_end_child(true);
        card_panels.set_shrink_start_child(true);
        card_panels.set_shrink_end_child(true);
        card_panels.set_wide_handle(true);
        toolbox.card_details.widget.set_visible(false);
        asset_preview.widget.set_visible(false);
        card_panels.set_visible(false);
        card_panels.notify["position"].connect(() => { remember_between_panels(); });

        card_split = new Gtk.Paned(Gtk.Orientation.HORIZONTAL);
        card_split.set_start_child(content_paned);
        card_split.set_end_child(card_panels);
        card_split.set_resize_start_child(false);
        card_split.set_resize_end_child(true);
        card_split.set_shrink_start_child(false);
        card_split.set_shrink_end_child(true);
        card_split.set_wide_handle(true);
        card_split.set_vexpand(true);
        card_split.set_hexpand(true);
        card_split.notify["position"].connect(() => { remember_beside_card(); });

        languages.offers_gpu = PLATFORM == "darwin";
        ai_panel = new AiPanel();
        ai_panel.follow_scheme_of(editor_buffer);
        ai_panel.assignments.inspect_requested.connect((project, assignment) => {
            if (toolbox.project_history_tool.prepare_assignment(project, assignment))
                show_place("history");
        });
        languages.translations_updated.connect(asset_preview.update_translation_languages);
        languages.automatic_translation_settings_changed.connect(() => {
            automatic_translation_settings_changed();
        });
        ai_split = new Gtk.Paned(Gtk.Orientation.HORIZONTAL);
        ai_split.set_start_child(card_split);
        ai_split.set_end_child(new PanelHolder(ai_panel.widget));
        ai_split.set_resize_start_child(false);
        ai_split.set_resize_end_child(true);
        ai_split.set_shrink_start_child(false);
        ai_split.set_shrink_end_child(true);
        ai_split.set_wide_handle(true);
        ai_panel.widget.set_visible(false);
        ai_split.set_vexpand(true);
        ai_split.set_hexpand(true);
        ai_split.notify["position"].connect(() => { remember_ai_panel(); });
        panels_area = new SizeReporter(ai_split);
        panels_area.resizing.connect((width, height) => { arrange_panels_in(width, height); });

        outer.append(panels_area);
        footer = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        outer.append(footer);
        return outer;
    }

    private void configure_validated_tag_style() {
        validated_tag_style.foreground_set = false;
        validated_tag_style.weight = (int) Pango.Weight.SEMIBOLD;
        validated_tag_style.weight_set = true;
        validated_tag_style.set_priority(editor_buffer.get_tag_table().get_size() - 1);

        var scheme = editor_buffer.get_style_scheme();
        if (scheme == null) {
            return;
        }
        var style = scheme.get_style("def:preprocessor");
        if (style == null || !style.foreground_set) {
            style = scheme.get_style("def:link-text");
        }
        if (style == null || !style.foreground_set) {
            return;
        }
        Gdk.RGBA color = {};
        if (color.parse(style.foreground)) {
            validated_tag_style.foreground_rgba = color;
        }
    }

    // With the key of one of the formatting commands.
    internal void format(string accelerator) {
        uint keyval;
        Gdk.ModifierType modifiers;
        Gtk.accelerator_parse(accelerator, out keyval, out modifiers);
        handle_markdown_key(keyval, modifiers);
    }

    private bool handle_markdown_key(uint keyval, Gdk.ModifierType state) {
        var modifiers = markdown_key_modifiers_from(state);
        if (handle_markdown_return(keyval, modifiers)) {
            return true;
        }
        if (!editor_view.get_editable()) {
            return false;
        }

        var action = MarkdownKeyMap.resolve(keyval, modifiers);
        switch (action.kind) {
            case MarkdownKeyActionKind.INLINE:
                return apply_inline_markdown(action.inline_command);
            case MarkdownKeyActionKind.LINE:
                return apply_line_markdown(action.line_command);
            case MarkdownKeyActionKind.CLEAR_FORMATTING:
                return apply_clear_markdown_formatting();
            default:
                return false;
        }
    }

    private static MarkdownKeyModifiers markdown_key_modifiers_from(Gdk.ModifierType state) {
        var relevant = MainKey.as_ctrl(state) & (
            Gdk.ModifierType.SHIFT_MASK |
            Gdk.ModifierType.CONTROL_MASK |
            Gdk.ModifierType.ALT_MASK |
            Gdk.ModifierType.SUPER_MASK
        );
        return (MarkdownKeyModifiers) (int) relevant;
    }

    private void ask_for_web_link() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_selection_bounds(out start, out end);
        Gtk.TextIter text_start;
        Gtk.TextIter text_end;
        editor_buffer.get_bounds(out text_start, out text_end);
        // With the pictures' places in it, so that the positions are the buffer's.
        var whole = editor_buffer.get_slice(text_start, text_end, true);
        var link = new WebLink.at(whole, start.get_offset(), end.get_offset());
        editor_buffer.get_iter_at_offset(out start, link.start);
        editor_buffer.get_iter_at_offset(out end, link.end);
        var before = editor_buffer.get_text(start, end, false);
        // They stay in place when other text changes meanwhile.
        var from = editor_buffer.create_mark(null, start, true);
        var to = editor_buffer.create_mark(null, end, false);

        var dialog = new WebLinkDialog(link);
        dialog.finished.connect((markdown) => {
            Gtk.TextIter at;
            Gtk.TextIter until;
            editor_buffer.get_iter_at_mark(out at, from);
            editor_buffer.get_iter_at_mark(out until, to);
            // Not in another card, or over what has been changed elsewhere.
            editor_buffer.get_bounds(out text_start, out text_end);
            if (!editor_view.editable || editor_buffer.get_text(at, until, false) != before ||
                (before == "" && editor_buffer.get_slice(text_start, text_end, true) != whole)) {
                said("The card's text changed in the meantime, so the link wasn't added.");
                return;
            }
            var length = markdown.char_count();
            apply_text_edit(at, until, new MarkdownTextEdit(markdown, length, length, false));
        });
        // After "finished", which the dialog says in its own answer to this.
        dialog.response.connect(() => {
            editor_buffer.delete_mark(from);
            editor_buffer.delete_mark(to);
            editor_view.grab_focus();
        });
        dialog.present(widget);
    }

    private bool apply_inline_markdown(MarkdownInlineCommand command) {
        if (command == MarkdownInlineCommand.LINK) {
            ask_for_web_link();
            return true;
        }
        Gtk.TextIter start;
        Gtk.TextIter end;
        var has_selection = editor_buffer.get_selection_bounds(out start, out end);
        if (!has_selection) {
            editor_buffer.get_iter_at_mark(out start, editor_buffer.get_insert());
            end = start;
        } else {
            var marker = MarkdownSelectionRules.inline_marker_for(command);
            if (marker != null && !selection_contains_line_break(start, end)) {
                expand_selection_to_surrounding_marker(ref start, ref end, (!) marker);
            }
        }

        var selected_text = editor_buffer.get_text(start, end, false);
        var edit = markdown_editing_controller.decide_inline_edit(
            selected_text,
            has_selection,
            command
        );
        if (!edit.changed) {
            return true;
        }
        apply_text_edit(start, end, edit);
        return true;
    }

    private bool apply_clear_markdown_formatting() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        if (editor_buffer.get_selection_bounds(out start, out end)) {
            var selected_text = editor_buffer.get_text(start, end, false);
            var edit = markdown_editing_controller.decide_inline_edit(
                selected_text,
                true,
                MarkdownInlineCommand.CLEAR_FORMATTING
            );
            if (edit.changed) {
                apply_text_edit(start, end, edit);
            }
            return true;
        }
        return apply_line_markdown(MarkdownLineCommand.CLEAR_STRUCTURE);
    }

    private void apply_text_edit(Gtk.TextIter start,
                                 Gtk.TextIter end,
                                 MarkdownTextEdit edit) {
        var insertion_offset = start.get_offset();
        editor_buffer.begin_user_action();
        editor_buffer.delete(ref start, ref end);
        editor_buffer.insert(ref start, edit.replacement, -1);

        Gtk.TextIter selection_start;
        Gtk.TextIter selection_end;
        editor_buffer.get_iter_at_offset(
            out selection_start,
            insertion_offset + edit.selection_start
        );
        editor_buffer.get_iter_at_offset(
            out selection_end,
            insertion_offset + edit.selection_end
        );
        if (edit.select_replacement) {
            editor_buffer.select_range(selection_end, selection_start);
        } else {
            editor_buffer.place_cursor(selection_end);
        }
        editor_buffer.end_user_action();
    }

    private bool apply_line_markdown(MarkdownLineCommand command) {
        Gtk.TextIter selection_start;
        Gtk.TextIter selection_end;
        var has_selection = editor_buffer.get_selection_bounds(
            out selection_start,
            out selection_end
        );
        if (!has_selection) {
            editor_buffer.get_iter_at_mark(
                out selection_start,
                editor_buffer.get_insert()
            );
            selection_end = selection_start;
        }

        var first_line = selection_start.get_line();
        var last_line = MarkdownSelectionRules.last_line_index(
            first_line,
            selection_end.get_line(),
            has_selection,
            selection_end.get_line_offset()
        );
        var lines = new string[last_line - first_line + 1];
        for (var index = 0; index < lines.length; index++) {
            Gtk.TextIter line_start;
            editor_buffer.get_iter_at_line(out line_start, first_line + index);
            Gtk.TextIter line_end = line_start;
            line_end.forward_to_line_end();
            lines[index] = editor_buffer.get_text(line_start, line_end, false);
        }
        var heading_level = 1;
        if (command == MarkdownLineCommand.CYCLE_HEADING) {
            Gtk.TextIter text_start;
            Gtk.TextIter above_end;
            editor_buffer.get_start_iter(out text_start);
            editor_buffer.get_iter_at_line(out above_end, first_line);
            heading_level = MarkdownEditingController.new_heading_level(
                editor_buffer.get_text(text_start, above_end, false).split("\n")
            );
        }
        var edits = markdown_editing_controller.decide_line_edits(lines, command, heading_level);

        var start_mark = editor_buffer.create_mark(null, selection_start, has_selection);
        var end_mark = editor_buffer.create_mark(null, selection_end, false);
        editor_buffer.begin_user_action();
        for (var index = edits.length - 1; index >= 0; index--) {
            var edit = edits[index];
            if (!edit.changed) {
                continue;
            }
            Gtk.TextIter line_start;
            editor_buffer.get_iter_at_line(out line_start, first_line + index);
            Gtk.TextIter remove_end = line_start;
            if (edit.remove_chars > 0) {
                remove_end.forward_chars(edit.remove_chars);
                editor_buffer.delete(ref line_start, ref remove_end);
            }
            if (edit.insertion.length > 0) {
                editor_buffer.insert(ref line_start, edit.insertion, -1);
            }
        }

        Gtk.TextIter restored_start;
        Gtk.TextIter restored_end;
        editor_buffer.get_iter_at_mark(out restored_start, start_mark);
        editor_buffer.get_iter_at_mark(out restored_end, end_mark);
        if (has_selection) {
            editor_buffer.select_range(restored_end, restored_start);
        } else {
            editor_buffer.place_cursor(restored_end);
        }
        editor_buffer.delete_mark(start_mark);
        editor_buffer.delete_mark(end_mark);
        editor_buffer.end_user_action();
        return true;
    }

    private bool selection_contains_line_break(Gtk.TextIter start, Gtk.TextIter end) {
        return editor_buffer.get_text(start, end, false).index_of_char('\n') >= 0;
    }

    private void expand_selection_to_surrounding_marker(ref Gtk.TextIter start,
                                                        ref Gtk.TextIter end,
                                                        string marker) {
        var marker_chars = marker.char_count();
        Gtk.TextIter before = start;
        Gtk.TextIter after = end;
        before.backward_chars(2);
        after.forward_chars(2);
        if (!MarkdownSelectionRules.should_expand_to_marker(
                marker,
                editor_buffer.get_text(before, start, false),
                editor_buffer.get_text(end, after, false))) {
            return;
        }
        before = start;
        after = end;
        before.backward_chars(marker_chars);
        after.forward_chars(marker_chars);
        start = before;
        end = after;
    }

    private bool handle_markdown_return(uint keyval, MarkdownKeyModifiers modifiers) {
        if (!MarkdownKeyMap.is_plain_return(keyval, modifiers) || !editor_view.get_editable()) {
            return false;
        }

        Gtk.TextIter selection_start;
        Gtk.TextIter selection_end;
        if (editor_buffer.get_selection_bounds(out selection_start, out selection_end)) {
            return false;
        }

        Gtk.TextIter cursor;
        editor_buffer.get_iter_at_mark(out cursor, editor_buffer.get_insert());
        Gtk.TextIter line_start = cursor;
        line_start.set_line_offset(0);
        var line_prefix = editor_buffer.get_text(line_start, cursor, false);
        var decision = markdown_editing_controller.decide_return(line_prefix);
        if (decision.action == MarkdownListAction.NONE) {
            return false;
        }

        editor_buffer.begin_user_action();
        if (decision.action == MarkdownListAction.END) {
            editor_buffer.delete(ref line_start, ref cursor);
            editor_buffer.insert(ref line_start, "\n", -1);
            editor_buffer.place_cursor(line_start);
        } else {
            editor_buffer.insert(ref cursor, "\n" + decision.continuation, -1);
            editor_buffer.place_cursor(cursor);
        }
        editor_buffer.end_user_action();
        return true;
    }

    private Gtk.Revealer build_find_replace_revealer() {
        var revealer = new Gtk.Revealer();
        revealer.set_transition_type(Gtk.RevealerTransitionType.SLIDE_DOWN);
        revealer.set_reveal_child(false);

        var frame = new Gtk.Frame(null);
        frame.add_css_class("card");
        frame.set_margin_top(6);
        frame.set_margin_bottom(6);
        frame.set_margin_start(8);
        frame.set_margin_end(8);

        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_start(8);
        box.set_margin_end(8);

        var find_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var find_label = new Gtk.Label("Find") { xalign = 0.0f };
        find_label.set_width_chars(8);
        find_entry = new Gtk.Entry();
        find_entry.set_hexpand(true);
        find_entry.set_placeholder_text("Search text");
        find_entry.update_property(Gtk.AccessibleProperty.LABEL, "Find text", -1);
        find_entry.activate.connect(() => {
            find_next_requested();
        });
        var find_next_btn = new Gtk.Button.with_label("Find Next");
        find_next_btn.clicked.connect(() => {
            find_next_requested();
        });
        var close_btn = new Gtk.Button.from_icon_name("window-close-symbolic");
        close_btn.set_tooltip_text("Close find and replace");
        close_btn.clicked.connect(() => {
            hide_find_replace_bar();
        });
        find_row.append(find_label);
        find_row.append(find_entry);
        find_row.append(find_next_btn);
        find_row.append(close_btn);

        replace_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var replace_label = new Gtk.Label("Replace") { xalign = 0.0f };
        replace_label.set_width_chars(8);
        replace_entry = new Gtk.Entry();
        replace_entry.set_hexpand(true);
        replace_entry.set_placeholder_text("Replacement text");
        replace_entry.update_property(Gtk.AccessibleProperty.LABEL, "Replacement text", -1);
        replace_entry.activate.connect(() => {
            replace_requested();
        });
        var replace_btn = new Gtk.Button.with_label("Replace");
        replace_btn.clicked.connect(() => {
            replace_requested();
        });
        var replace_all_btn = new Gtk.Button.with_label("Replace All");
        replace_all_btn.clicked.connect(() => {
            replace_all_requested();
        });
        replace_row.append(replace_label);
        replace_row.append(replace_entry);
        replace_row.append(replace_btn);
        replace_row.append(replace_all_btn);

        var key = new Gtk.EventControllerKey();
        key.key_pressed.connect((keyval, keycode, state) => {
            if (keyval == Gdk.Key.Escape) {
                hide_find_replace_bar();
                editor_view.grab_focus();
                return true;
            }
            return false;
        });
        find_entry.add_controller(key);
        var replace_key = new Gtk.EventControllerKey();
        replace_key.key_pressed.connect((keyval, keycode, state) => {
            if (keyval == Gdk.Key.Escape) {
                hide_find_replace_bar();
                editor_view.grab_focus();
                return true;
            }
            return false;
        });
        replace_entry.add_controller(replace_key);

        box.append(find_row);
        box.append(replace_row);
        frame.set_child(box);
        revealer.set_child(frame);
        return revealer;
    }

    private Gtk.Widget build_version_page() {
        var page = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        var back = new Gtk.Button.with_label("Back to the Card");
        back.set_halign(Gtk.Align.START);
        back.set_margin_top(12);
        back.set_margin_start(12);
        back.clicked.connect(() => {
            show_editor_mode();
            editor_view.grab_focus();
        });
        page.append(back);
        page.append((!) toolbox.history_tool.version_widget);
        return page;
    }

    private Gtk.Widget build_search_page(GLib.ListModel search_model) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_start(8);
        box.set_margin_end(8);

        search_summary_label = new Gtk.Label("Search results will appear here.") { xalign = 0.0f };
        search_summary_label.add_css_class("dim-label");
        box.append(search_summary_label);

        search_selection = new Gtk.SingleSelection(search_model);
        var search_factory = new Gtk.SignalListItemFactory();
        search_factory.setup.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var row = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
            var title = new Gtk.Label("") { xalign = 0.0f };
            title.add_css_class("title-5");
            title.set_ellipsize(Pango.EllipsizeMode.END);
            var snippet = new Gtk.Label("") { xalign = 0.0f };
            snippet.add_css_class("dim-label");
            snippet.set_wrap(true);
            snippet.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
            snippet.set_max_width_chars(80);
            row.append(title);
            row.append(snippet);
            list_item.set_child(row);
        });
        search_factory.bind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var result = list_item.get_item() as SearchCardResult;
            var row = list_item.get_child() as Gtk.Box;
            var title = row.get_first_child() as Gtk.Label;
            var snippet = title.get_next_sibling() as Gtk.Label;
            if (result == null) {
                snippet.set_attributes(null); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the search list only holds results
                title.set_text(""); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the search list only holds results
                snippet.set_text(""); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the search list only holds results
                return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the search list only holds results
            }
            title.set_text(result.title);
            snippet.set_text(result.snippet);
            var pdf = result as SearchPdfResult;
            Pango.AttrList? attributes = null;
            if (pdf != null && pdf.snippet_ranges.length > 0) {
                attributes = new Pango.AttrList();
                foreach (var range in pdf.snippet_ranges) {
                    var bold = Pango.attr_weight_new(Pango.Weight.BOLD);
                    bold.start_index = (uint) range.start_byte;
                    bold.end_index = (uint) range.end_byte;
                    attributes.insert((owned) bold);
                }
            }
            snippet.set_attributes(attributes);
        });

        search_list = new Gtk.ListView(search_selection, search_factory);
        search_list.activate.connect((position) => {
            search_result_activated((uint) position);
        });

        var scroll = new Gtk.ScrolledWindow();
        scroll.set_vexpand(true);
        scroll.set_child(search_list);
        box.append(scroll);

        return box;
    }
}

}
