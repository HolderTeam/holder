namespace HolderLinux {

internal class HistoryLaneGutter : Gtk.DrawingArea {
    private HistoryLaneLayout? layout; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private int lane_count = 1;
    private bool is_merge = false;

    public HistoryLaneGutter() {
        set_content_width(36);
        set_content_height(36);
        set_hexpand(false);
        set_vexpand(true);
        add_css_class("history-lane-gutter");
        // A static function: a closure would hold this gutter, and the gutter holds its draw
        // function, so neither would ever be freed.
        set_draw_func(draw);
    }

    private static void draw(Gtk.DrawingArea area, Cairo.Context cr, int width, int height) {
        ((HistoryLaneGutter) area).draw_lane(area, cr, width, height);
    }

    public void set_layout(HistoryLaneLayout layout, int lane_count, bool is_merge) {
        this.layout = layout;
        this.lane_count = lane_count;
        this.is_merge = is_merge;
        set_content_width(HistoryLaneGeometry.gutter_width(lane_count));
        set_tooltip_text(HistoryLaneGeometry.tooltip(layout, lane_count));
        queue_draw();
    }

    private void draw_lane(Gtk.DrawingArea area, Cairo.Context cr, int width, int height) {
        if (layout == null) return;
        var lane_layout = (!) layout;
        var color = area.get_color();
        double x = HistoryLaneGeometry.lane_x(lane_layout.node_lane, width, lane_count);
        double y = HistoryLaneGeometry.node_y(height);
        cr.set_line_width(1.5);
        cr.set_source_rgba(color.red, color.green, color.blue, 0.58);

        foreach (var lane in lane_layout.incoming_lanes) {
            double incoming_x = HistoryLaneGeometry.lane_x(lane, width, lane_count);
            cr.move_to(incoming_x, 0.0);
            cr.line_to(incoming_x, y);
            cr.stroke();
        }

        foreach (var lane in lane_layout.outgoing_lanes) {
            if (HistoryLaneGeometry.contains_lane(lane_layout.parent_lanes, lane)) continue;
            double outgoing_x = HistoryLaneGeometry.lane_x(lane, width, lane_count);
            cr.move_to(outgoing_x, y);
            cr.line_to(outgoing_x, height);
            cr.stroke();
        }
        foreach (var lane in lane_layout.parent_lanes) {
            double parent_x = HistoryLaneGeometry.lane_x(lane, width, lane_count);
            if (lane == lane_layout.node_lane) {
                cr.move_to(x, y);
                cr.line_to(x, height);
            } else {
                double bend_y = HistoryLaneGeometry.bend_y(y, height);
                cr.move_to(x, y);
                cr.line_to(parent_x, bend_y);
                cr.line_to(parent_x, height);
            }
            cr.stroke();
        }

        cr.set_source_rgba(color.red, color.green, color.blue, 0.92);
        if (HistoryLaneGeometry.draws_merge_marker(is_merge, lane_layout)) {
            cr.move_to(x, y - 5.0);
            cr.line_to(x + 5.0, y);
            cr.line_to(x, y + 5.0);
            cr.line_to(x - 5.0, y);
            cr.close_path();
            cr.fill();
        } else {
            cr.arc(x, y, 4.0, 0.0, 2.0 * Math.PI);
            cr.fill();
        }
    }
}

// Keep each request tied to the exact save that opened the window, even across refreshes.
private class HistoryContributorWindow : Gtk.Window {
    private Gtk.Box content = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);

    public HistoryContributorWindow(Gtk.Window parent, IHistoryEvidenceApi api, string project_id,
                                    HistoryAttribution match, string name, string email,
                                    int64 authored_at, string oid) {
        Object(transient_for: parent, modal: true, destroy_with_parent: true,
               title: match.state == "ambiguous" ? "Competing claims" : "Contributor",
               default_width: 460, default_height: 630);
        set_titlebar(new Gtk.HeaderBar());
        var keys = new Gtk.ShortcutController();
        keys.add_shortcut(new Gtk.Shortcut(new Gtk.KeyvalTrigger(Gdk.Key.Escape, 0),
                                           new Gtk.NamedAction("window.close")));
        ((Gtk.Widget) this).add_controller(keys);
        content.margin_top = content.margin_bottom = content.margin_start = content.margin_end = 18;
        var scroll = new Gtk.ScrolledWindow() { hscrollbar_policy = Gtk.PolicyType.NEVER };
        scroll.set_child(content);
        set_child(scroll);
        line("%s <%s>".printf(name, email), "heading");
        line("Authored: " + HistoryPresenter.exact_time(authored_at));
        line("Commit: " + oid, "caption");
        load.begin(api, project_id, match, name, email, authored_at);
    }

    private Gtk.Label line(string text, string? style = null) {
        var label = new Gtk.Label(text) {
            xalign = 0.0f, selectable = true, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
        };
        if (style != null) label.add_css_class((!) style);
        content.append(label);
        return label;
    }

    private async void load(IHistoryEvidenceApi api, string project_id, HistoryAttribution match,
                            string name, string email, int64 authored_at) {
        var status = line("Loading evidence…", "dim-label");
        HistoryAuthorEvidence evidence;
        try {
            evidence = yield api.history_author_evidence(project_id, name, email, authored_at);
        } catch (Error e) {
            status.label = "Evidence unavailable. Refresh History and try again.";
            return;
        }
        if (evidence.state != match.state || evidence.identity_id != match.identity_id ||
                evidence.claims.length == 0) {
            status.label = "Attribution changed. Refresh History.";
            return;
        }
        content.remove(status);
        var shown = new Gee.HashSet<string>();
        foreach (var person in evidence.claims) {
            if (!shown.add(person.identity_id)) continue;
            content.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
            line(person.display_name.strip() == "" ? "Unnamed person" : person.display_name, "title-3");
            line("Person: " + person.identity_id, "caption");
            if (person.commit_count > 0) {
                line("Commits: " + person.commit_count.to_string() +
                     (evidence.partial_directory ? " in the latest 200" : " in this project"));
                foreach (var author in person.authors) line(author);
            }
            foreach (var claim in evidence.claims) {
                if (claim.identity_id == person.identity_id) show_claim(claim);
            }
        }
    }

    private void show_claim(HistoryAuthorClaim claim) {
        line("Supporting claim", "heading");
        line(claim.claim_id, "caption");
        if (claim.valid_from != null) line("From: " + HistoryPresenter.exact_time((!) claim.valid_from));
        if (claim.valid_until != null) line("Before: " + HistoryPresenter.exact_time((!) claim.valid_until));
        if (claim.valid_from == null && claim.valid_until == null) line("All author times");
        if (claim.asserted_by != "") line("Asserted by: " + claim.asserted_by);
        if (claim.source != "") line("Source: " + claim.source);
        if (claim.corrects != "") line("Corrects: " + claim.corrects);
    }
}

// Recheck all loaded rows during layout. An older page can introduce a namesake.
private class HistoryNames : Object {
    private Gee.HashMap<string, string> owners = new Gee.HashMap<string, string>();

    public void record(string label, HistoryAttribution? match) {
        if (match == null || match.state != "resolved" || match.identity_id == "") return;
        if (!owners.has_key(label)) owners[label] = match.identity_id;
        else if (owners[label] != match.identity_id) owners[label] = "";
    }

    public string suffix(string label, HistoryAttribution? match) {
        return match != null && match.state == "resolved" && match.identity_id != "" && owners[label] == ""
            ? " · " + match.short_id() : "";
    }
}

private class HistoryEntryRow : Gtk.ListBoxRow {
    public Gtk.Label meta;
    public CardHistoryEntry entry { get; construct; }
    public signal void save_activated(CardHistorySave save);
    private HistoryLaneGutter lane_gutter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public HistoryEntryRow(CardHistoryEntry entry) {
        Object(entry: entry);
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 3);
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_end(8);

        var summary = new Gtk.Label(HistoryPresenter.entry_title(entry)) {
            xalign = 0.0f,
            wrap = true
        };
        summary.add_css_class("heading");
        box.append(summary);

        meta = new Gtk.Label(null) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        meta.add_css_class("dim-label");
        meta.add_css_class("caption");
        box.append(meta);
        if (entry.saves.length > 1) {
            var saves = new Gtk.Expander(HistoryPresenter.saves_expander_label(entry.saves.length));
            var saves_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
            foreach (var save in entry.saves) {
                var text = HistoryPresenter.save_button_label(save);
                if (save.attribution != null || entry.attribution?.state == "mixed")
                    text += " · " + HistoryPresenter.exact_credit(entry, save);
                var button = new Gtk.Button.with_label(text);
                ((Gtk.Label) button.get_child()).wrap = true;
                button.add_css_class("flat");
                button.set_halign(Gtk.Align.START);
                button.clicked.connect(() => { save_activated(save); });
                saves_box.append(button);
            }
            saves.set_child(saves_box);
            box.append(saves);
        }
        lane_gutter = new HistoryLaneGutter();
        var row_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        row_box.append(lane_gutter);
        row_box.append(box);
        set_child(row_box);
    }

    public void update_lane(HistoryLaneLayout layout, int lane_count) {
        lane_gutter.set_layout(layout, lane_count, entry.is_merge);
    }
}

private class ProjectHistoryActivityRow : Gtk.ListBoxRow {
    public ProjectHistoryActivity activity { get; construct; }
    private HistoryLaneGutter lane_gutter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public Gtk.Label meta;
    public string description;

    public ProjectHistoryActivityRow(ProjectHistoryActivity activity, Gtk.Widget content, Gtk.Label meta) {
        Object(activity: activity);
        this.meta = meta;
        description = meta.label;
        lane_gutter = new HistoryLaneGutter();
        var row_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        row_box.append(lane_gutter);
        row_box.append(content);
        set_child(row_box);
    }

    public void update_lane(HistoryLaneLayout layout, int lane_count) {
        lane_gutter.set_layout(layout, lane_count, activity.is_merge);
    }
}

private class HistorySelectionScope : Object, IHistoryScope {
    public Gtk.SingleSelection? project_selection { get; set; }
    public Gtk.SingleSelection? card_selection { get; set; }

    public Project? current_project() {
        return project_selection != null
            ? project_selection.get_selected_item() as Project : null;
    }

    public CardSummary? current_card() {
        return card_selection != null
            ? card_selection.get_selected_item() as CardSummary : null;
    }
}

// The open card's versions, or everything that happened in the project.
public enum HistoryPart {
    CARD,
    PROJECT
}

public class HistoryToolView : Object, IToolShellAdapter {
    private HistoryPart part;
    private IHolderApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private HistoryController controller = new HistoryController(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private HistorySelectionScope scope = new HistorySelectionScope(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box actions_bar; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Stack content_stack; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ListBox timeline; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ListBox project_timeline; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.DropDown project_kind_filter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.StringList project_kind_options; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button load_older_project_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button load_older_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton since_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton change_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ToggleButton version_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label detail_title; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label detail_meta; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box contributor;
    private Gtk.Label git_oid_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label git_parents_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label git_author_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label git_authored_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label git_committed_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label git_message_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // How many characters of the comparison are about tags, not the card's text.
    private int tag_text_length = 0;
    private Gtk.Button copy_as_card_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button copy_text_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button copy_commit_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button restore_version_button; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.TextView diff_view; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.TextTag diff_added_tag; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.TextTag diff_removed_tag; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ITextClipboard clipboard; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? bound_project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? bound_card_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ulong project_selection_handler_id = 0;
    private ulong card_selection_handler_id = 0;
    // The card the shown comparison belongs to, so a refresh only keeps the user's chosen row for
    // the same card and not for another card that happens to share a commit.
    private string? detail_card_id = null; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private const uint ASSIGNMENT_FILTER = 7;
    private uint project_serial = 0;
    private string assignment_cursor = "";
    private string? focused_assignment;
    private string? assignment_project;
    private Gtk.Stack project_filters;
    private bool tool_visible = false;
    private bool selecting_initial_row = false;
    private bool setting_comparison_mode = false;

    // The list: the card's versions, or the project's activity.
    public Gtk.Widget widget { get; private set; }
    // The version that was picked, compared with the others. It needs more room than the list.
    public Gtk.Widget? version_widget { get; private set; default = null; }
    public string tool_id { owned get { return "history"; } }
    public string tool_label { owned get { return "History"; } }

    public signal void error_reported(string title, string details);
    public signal void history_text_copied(string text);
    public signal void version_opened();
    public signal void copy_as_card_requested(string title, string text);
    public signal void assignment_undone(string project_id);
    public signal void restore_succeeded(string project_id, string card_id);
    public signal void project_history_card_open_requested(string card_id);
    public signal void project_history_resource_open_requested(string resource_id);
    public signal void project_history_ai_thread_open_requested(string thread_id);
    public signal void debug_log_requested(string line);

    // The clipboard defaults to the display's; tests pass a fake so they need no display.
    public HistoryToolView(HistoryPart part = HistoryPart.CARD, ITextClipboard? clipboard = null) {
        this.part = part;
        this.clipboard = clipboard ?? new GtkTextClipboard();
        widget = build_ui();
    }

    public Gtk.Widget get_content_widget() { return widget; }
    public Gtk.Widget? get_actions_widget() { return actions_bar; }

    public void set_api_client(IHolderApi? api) {
        if (this.api != api) focused_assignment = null;
        this.api = api;
        queue_refresh();
    }

    public void bind_context(Gtk.SingleSelection project_selection,
                             Gtk.SingleSelection card_selection) {
        if (bound_project_selection != null && project_selection_handler_id != 0) {
            ((!) bound_project_selection).disconnect(project_selection_handler_id);
        }
        if (bound_card_selection != null && card_selection_handler_id != 0) {
            ((!) bound_card_selection).disconnect(card_selection_handler_id);
        }
        bound_project_selection = project_selection;
        bound_card_selection = card_selection;
        scope.project_selection = project_selection;
        scope.card_selection = card_selection;
        project_selection_handler_id = project_selection.notify["selected-item"].connect(() => { queue_refresh(); });
        card_selection_handler_id = card_selection.notify["selected-item"].connect(() => { queue_refresh(); });
        queue_refresh();
    }

    // The workspace opens History immediately after this. Keep the card selection intact.
    internal bool prepare_assignment(string project_id, string assignment_id) {
        if (part != HistoryPart.PROJECT || selected_project()?.project_id != project_id ||
            assignment_id == "") return false;
        assignment_project = project_id;
        focused_assignment = assignment_id;
        return true;
    }

    public void set_tool_visible(bool visible) {
        tool_visible = visible;
        if (visible) queue_refresh();
        else if (focused_assignment != null) {
            focused_assignment = null;
            controller.begin_refresh(); // Discard any pending lookup when leaving History.
        }
    }

    public void refresh() { queue_refresh(); }

    public ToolScopeSnapshot get_scope_snapshot(Project? selected_project,
                                                 CardSummary? selected_card) {
        // The project's history stays the project's when a card is open.
        if (part == HistoryPart.PROJECT) selected_card = null;
        var project_id = selected_project != null ? selected_project.project_id : null;
        var project_label = selected_project != null ? selected_project.label : "Projects";
        var card_id = selected_card != null ? selected_card.card_id : null;
        var card_label = "Select a card";
        if (selected_card != null) card_label = selected_card.title;
        else if (part == HistoryPart.PROJECT) card_label = "All activity";
        var mode = selected_card != null ? ToolScopeMode.CARD_FOCUS : ToolScopeMode.PROJECT_ROOT;
        if (selected_project == null) mode = ToolScopeMode.PROJECTS_ROOT;
        return new ToolScopeSnapshot(
            tool_id, tool_label, project_id, project_label, card_id, card_label, mode, false
        );
    }

    public async bool navigate_to_projects_root(string? selected_project_id) { return true; }
    public async bool navigate_to_project_root(string project_id) { return true; }
    public async bool navigate_to_card(string card_id) { return true; }

    private Gtk.Widget build_ui() {
        actions_bar = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var refresh_button = new Gtk.Button.from_icon_name("view-refresh-symbolic");
        refresh_button.set_tooltip_text("Refresh history");
        refresh_button.clicked.connect(() => { queue_refresh(); });
        actions_bar.append(refresh_button);

        content_stack = new Gtk.Stack();
        content_stack.set_vexpand(true);
        content_stack.set_hexpand(true);
        content_stack.add_named(message_page(
            "document-open-recent-symbolic",
            part == HistoryPart.PROJECT ? "Select a project" : "Select a card",
            part == HistoryPart.PROJECT
                ? "History shows what happened in the project."
                : "History shows how the selected card reached its current saved version."
        ), "empty");
        content_stack.add_named(message_page(
            "content-loading-symbolic", "Loading history…", "Reading saved versions from Git."
        ), "loading");
        content_stack.add_named(message_page(
            "dialog-error-symbolic",
            "History unavailable",
            "Holder could not read the saved history. Try refreshing it."
        ), "error");
        if (part == HistoryPart.PROJECT) {
            content_stack.add_named(build_project_history(), "project");
        } else {
            content_stack.add_named(build_versions(), "history");
            version_widget = build_version();
        }
        content_stack.set_visible_child_name("empty");
        return content_stack;
    }

    private Gtk.Widget build_versions() {
        timeline = new Gtk.ListBox();
        timeline.set_selection_mode(Gtk.SelectionMode.SINGLE);
        timeline.add_css_class("boxed-list");
        timeline.update_property(Gtk.AccessibleProperty.LABEL, "Saved versions", -1);
        timeline.row_selected.connect((row) => {
            if (selecting_initial_row) return;
            var history_row = row as HistoryEntryRow;
            if (history_row != null) {
                set_default_comparison_mode(history_row.entry);
                request_comparison(history_row.entry);
            }
        });
        // Also when it was already the selected one.
        timeline.row_activated.connect(() => { version_opened(); });
        var timeline_scroll = new Gtk.ScrolledWindow();
        timeline_scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        timeline_scroll.set_vexpand(true);
        timeline_scroll.set_child(timeline);
        var timeline_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        timeline_box.set_vexpand(true);
        timeline_box.append(timeline_scroll);
        load_older_button = new Gtk.Button.with_label("Load older history");
        load_older_button.set_margin_start(6);
        load_older_button.set_margin_end(6);
        load_older_button.set_margin_bottom(6);
        load_older_button.set_visible(false);
        load_older_button.clicked.connect(() => { load_older.begin(); });
        timeline_box.append(load_older_button);
        return timeline_box;
    }

    private Gtk.Widget build_version() {
        var detail = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        detail.set_margin_top(12);
        detail.set_margin_bottom(12);
        detail.set_margin_start(12);
        detail.set_margin_end(12);

        var comparison_modes = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        comparison_modes.add_css_class("linked");
        since_button = new Gtk.ToggleButton.with_label("Since this version");
        since_button.set_active(true);
        since_button.toggled.connect(() => {
            if (!setting_comparison_mode && since_button.get_active()) {
                request_selected_comparison();
            }
        });
        comparison_modes.append(since_button);
        change_button = new Gtk.ToggleButton.with_label("This change");
        change_button.set_group(since_button);
        change_button.toggled.connect(() => {
            if (!setting_comparison_mode && change_button.get_active()) {
                request_selected_comparison();
            }
        });
        comparison_modes.append(change_button);
        version_button = new Gtk.ToggleButton.with_label("View version");
        version_button.set_group(since_button);
        version_button.toggled.connect(() => {
            if (!setting_comparison_mode && version_button.get_active()) {
                request_selected_comparison();
            }
        });
        comparison_modes.append(version_button);
        detail.append(comparison_modes);

        detail_title = new Gtk.Label("Select a saved version") { xalign = 0.0f };
        detail_title.add_css_class("title-3");
        detail.append(detail_title);
        detail_meta = new Gtk.Label("Compare it with the current saved version.") {
            xalign = 0.0f,
            wrap = true
        };
        detail_meta.add_css_class("dim-label");
        detail.append(detail_meta);
        contributor = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        detail.append(contributor);

        // They wrap, so the card can be narrow while panels are open beside it.
        var copy_actions = new Gtk.FlowBox() {
            selection_mode = Gtk.SelectionMode.NONE,
            column_spacing = 6,
            row_spacing = 6,
            max_children_per_line = 4,
            halign = Gtk.Align.START
        };
        copy_as_card_button = new Gtk.Button.with_label("Copy as card");
        copy_as_card_button.set_sensitive(false);
        copy_as_card_button.clicked.connect(copy_detail_as_card);
        copy_actions.append(new Gtk.FlowBoxChild() { child = copy_as_card_button, focusable = false });
        copy_text_button = new Gtk.Button.with_label("Copy text");
        copy_text_button.set_sensitive(false);
        copy_text_button.clicked.connect(copy_detail_text);
        copy_actions.append(new Gtk.FlowBoxChild() { child = copy_text_button, focusable = false });
        copy_commit_button = new Gtk.Button.with_label("Copy commit ID");
        copy_commit_button.set_sensitive(false);
        copy_commit_button.clicked.connect(copy_commit_id);
        copy_actions.append(new Gtk.FlowBoxChild() { child = copy_commit_button, focusable = false });
        restore_version_button = new Gtk.Button.with_label("Restore this version");
        restore_version_button.set_sensitive(false);
        restore_version_button.add_css_class("suggested-action");
        restore_version_button.clicked.connect(confirm_restore_selected_version);
        copy_actions.append(new Gtk.FlowBoxChild() { child = restore_version_button, focusable = false });
        detail.append(copy_actions);

        var git_details = new Gtk.Expander("Git details");
        var git_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        git_oid_label = git_detail_label();
        git_parents_label = git_detail_label();
        git_author_label = git_detail_label();
        git_authored_label = git_detail_label();
        git_committed_label = git_detail_label();
        git_message_label = git_detail_label();
        git_box.append(git_oid_label);
        git_box.append(git_parents_label);
        git_box.append(git_author_label);
        git_box.append(git_authored_label);
        git_box.append(git_committed_label);
        git_box.append(git_message_label);
        git_details.set_child(git_box);
        detail.append(git_details);

        diff_view = new Gtk.TextView();
        diff_view.set_editable(false);
        diff_view.set_cursor_visible(false);
        diff_view.set_monospace(true);
        diff_view.update_property(Gtk.AccessibleProperty.LABEL, "Saved version", -1);
        diff_view.set_wrap_mode(Gtk.WrapMode.NONE);
        var diff_buffer = diff_view.get_buffer();
        diff_added_tag = diff_buffer.create_tag(
            "history-added", "foreground", "#33d17a"
        );
        diff_removed_tag = diff_buffer.create_tag(
            "history-removed", "foreground", "#f66151"
        );
        var diff_scroll = new Gtk.ScrolledWindow();
        diff_scroll.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC);
        diff_scroll.set_vexpand(true);
        diff_scroll.set_hexpand(true);
        diff_scroll.set_child(diff_view);
        diff_scroll.set_min_content_height(120);
        detail.append(diff_scroll);

        // So that it needs no more height than the card's text does, also with large text.
        var page = new Gtk.ScrolledWindow();
        page.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        page.set_child(detail);
        return page;
    }

    private Gtk.Widget build_project_history() {
        var page = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        page.set_margin_top(8);
        page.set_margin_start(8);
        page.set_margin_end(8);
        var filter_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        filter_row.append(new Gtk.Label("Show:") { xalign = 0.0f });
        project_kind_options = new Gtk.StringList(null);
        string[] filter_labels = { "All activity", "Cards", "Resources", "Locations", "AI data",
                                   "Project settings", "Other Git changes", "Assistant assignments" };
        foreach (var label in filter_labels) {
            project_kind_options.append(label);
        }
        project_kind_filter = new Gtk.DropDown(project_kind_options, null);
        project_kind_filter.set_tooltip_text("Filter project history by affected object kind");
        project_kind_filter.notify["selected"].connect(() => {
            if (tool_visible && selected_project() != null) {
                queue_refresh();
            }
        });
        filter_row.append(project_kind_filter);
        var all = new Gtk.Button.with_label("Show all assignments") { halign = Gtk.Align.START };
        all.clicked.connect(() => {
            focused_assignment = null;
            if (project_kind_filter.selected == ASSIGNMENT_FILTER) queue_refresh();
            else project_kind_filter.selected = ASSIGNMENT_FILTER;
        });
        project_filters = new Gtk.Stack() { halign = Gtk.Align.START };
        project_filters.add_named(filter_row, "filters");
        project_filters.add_named(all, "assignment");
        page.append(project_filters);
        project_timeline = new Gtk.ListBox();
        project_timeline.set_selection_mode(Gtk.SelectionMode.NONE);
        project_timeline.add_css_class("boxed-list");
        var scroll = new Gtk.ScrolledWindow();
        scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        scroll.set_vexpand(true);
        scroll.set_child(project_timeline);
        page.append(scroll);
        load_older_project_button = new Gtk.Button.with_label("Load older activity");
        load_older_project_button.set_visible(false);
        load_older_project_button.clicked.connect(() => { load_older_project.begin(); });
        page.append(load_older_project_button);
        return page;
    }

    private string? selected_project_kind() {
        return HistoryPresenter.project_kind_for_index(project_kind_filter.get_selected());
    }

    private Gtk.Widget message_page(string icon_name, string title_text, string body_text) {
        var status = new Adw.StatusPage();
        status.set_icon_name(icon_name);
        status.set_title(title_text);
        status.set_description(body_text);
        return status;
    }

    private Gtk.Label git_detail_label() {
        return new Gtk.Label("") { xalign = 0.0f, selectable = true, wrap = true };
    }

    private Project? selected_project() {
        return scope.current_project();
    }

    private CardSummary? selected_card() {
        return part == HistoryPart.PROJECT ? null : scope.current_card();
    }

    private void apply_detail(HistoryDetailText detail) {
        detail_title.set_text(detail.title);
        detail_meta.set_text(detail.meta);
    }

    private void queue_refresh() {
        if (focused_assignment != null && selected_project()?.project_id != assignment_project)
            focused_assignment = null;
        var serial = controller.begin_refresh();
        if (!tool_visible) return;
        refresh_async.begin(serial);
    }

    private async void refresh_async(uint serial) {
        var history_api = api as IHistoryApi;
        var project_history_api = api as IProjectHistoryApi;
        var project = selected_project();
        var card = selected_card();
        if (part == HistoryPart.CARD && (card == null || project == null || card.project_id != project.project_id)) {
            // A save leaves no card selected for a moment, so the picked version is kept.
            content_stack.set_visible_child_name("empty");
            return;
        }
        switch (HistoryController.plan_refresh(
            project, card, history_api != null, project_history_api != null
        )) {
            case HistoryRefreshPlan.NO_PROJECT:
            case HistoryRefreshPlan.CARD_UNAVAILABLE:
                if (part == HistoryPart.PROJECT) clear_project_timeline();
                else clear_timeline();
                content_stack.set_visible_child_name("empty");
                return;
            case HistoryRefreshPlan.PROJECT_UNAVAILABLE:
                clear_project_timeline();
                content_stack.set_visible_child_name("empty");
                return;
            case HistoryRefreshPlan.LOAD_PROJECT:
                yield refresh_project_history((!) project, (!) project_history_api, serial);
                return;
            default:
                yield refresh_card_history((!) project, (!) card, (!) history_api, serial);
                return;
        }
    }

    private async void refresh_project_history(Project project,
                                               IProjectHistoryApi history_api,
                                               uint serial) {
        content_stack.set_visible_child_name("loading");
        project_serial = serial;
        assignment_cursor = "";
        project_filters.visible_child_name = focused_assignment == null ? "filters" : "assignment";
        if (focused_assignment != null || project_kind_filter.get_selected() == ASSIGNMENT_FILTER) {
            yield load_assignments(project.project_id, serial);
            return;
        }
        var load = yield controller.load_project_page(
            history_api, project.project_id, selected_project_kind(), serial
        );
        if (load.stale) return;
        if (load.error_message != null) {
            content_stack.set_visible_child_name("error");
            error_reported("Failed to load project history", (!) load.error_message);
            return;
        }
        render_project_activities(((!) load.page).activities);
        update_load_older_project_button();
        content_stack.set_visible_child_name("project");
        debug_log_requested((!) load.debug_line);
    }

    private async void refresh_card_history(Project project,
                                            CardSummary card,
                                            IHistoryApi history_api,
                                            uint serial) {
        var selected_oid = detail_card_id == card.card_id ? selected_detail_oid() : null;
        bool exact_save = controller.detail_entry != null && ((!) controller.detail_entry).saves.length == 1;
        content_stack.set_visible_child_name("loading");
        var load = yield controller.load_card_page(
            history_api, project.project_id, card.card_id, serial
        );
        if (load.stale) return;
        if (load.error_message != null) {
            clear_timeline();
            content_stack.set_visible_child_name("error");
            error_reported("Failed to load card history", (!) load.error_message);
            debug_log_requested((!) load.debug_line);
            return;
        }
        var page = (!) load.page;
        clear_timeline_rows();
        append_entries(page.entries);
        update_load_older_button();
        content_stack.set_visible_child_name("history");
        debug_log_requested((!) load.debug_line);
        if (page.entries.length == 0) {
            clear_detail_state();
            apply_detail(HistoryPresenter.no_history_detail());
            return;
        }
        // Keep the user's explicit choice only when this is the same row restored by a
        // background refresh. New selections use their context-sensitive default.
        var match = HistoryPresenter.find_entry(page.entries, selected_oid, exact_save);
        selecting_initial_row = true;
        timeline.select_row(timeline.get_row_at_index(match != null ? ((!) match).index : 0));
        selecting_initial_row = false;
        var entry = match != null ? ((!) match).entry : page.entries[0];
        if (match == null) set_default_comparison_mode(entry);
        request_comparison(entry);
    }

    private void request_comparison(CardHistoryEntry entry) {
        var serial = controller.begin_comparison(entry);
        var card = selected_card();
        detail_card_id = card != null ? ((!) card).card_id : null;
        restore_version_button.set_sensitive(
            HistoryPresenter.can_restore(entry, controller.captured_head_oid)
        );
        update_git_details(entry);
        load_comparison.begin(entry, serial);
    }

    private void request_selected_comparison() {
        // A shown row always has a detail entry (selecting it requests its comparison), so there is
        // nothing to compare when there is none.
        if (controller.detail_entry != null) {
            request_comparison((!) controller.detail_entry);
        }
    }

    private void set_default_comparison_mode(CardHistoryEntry entry) {
        setting_comparison_mode = true;
        if (HistoryPresenter.default_mode(entry, controller.captured_head_oid)
            == HistoryComparisonMode.CHANGE) {
            change_button.set_active(true);
        } else {
            since_button.set_active(true);
        }
        setting_comparison_mode = false;
    }

    private async void load_comparison(CardHistoryEntry entry, uint serial) {
        var history_api = api as IHistoryApi;
        var mode = HistoryPresenter.mode_for_toggles(
            version_button.get_active(), change_button.get_active()
        );
        var plan = controller.plan_comparison(scope, history_api != null, entry, mode);
        if (plan.kind == HistoryComparisonKind.SKIP) return;
        if (plan.kind == HistoryComparisonKind.CURRENT_VERSION) {
            apply_detail(HistoryPresenter.current_version_detail());
            diff_view.get_buffer().set_text("");
            return;
        }
        apply_detail(HistoryPresenter.loading_detail(entry));
        var load = yield controller.load_comparison((!) history_api, scope, entry, plan, serial);
        if (load.stale) return;
        apply_detail((!) load.detail);
        if (load.failed) {
            diff_view.get_buffer().set_text("");
        } else if (mode == HistoryComparisonMode.VERSION) {
            render_version(((!) load.comparison).to_version);
        } else {
            render_diff((!) load.comparison);
        }
        debug_log_requested((!) load.debug_line);
    }

    private async void load_older() {
        var history_api = api as IHistoryApi;
        var plan = controller.plan_load_older(scope, history_api != null);
        if (plan == null) return;
        load_older_button.set_sensitive(false);
        load_older_button.set_label(HistoryPresenter.LOADING_OLDER_LABEL);
        var result = yield controller.load_older((!) history_api, scope, (!) plan);
        if (result.outcome == HistoryOlderOutcome.APPENDED) {
            append_entries(((!) result.page).entries);
            debug_log_requested((!) result.debug_line);
        } else if (result.outcome == HistoryOlderOutcome.FAILED) {
            error_reported("Failed to load older card history", (!) result.error_message);
            debug_log_requested((!) result.debug_line);
        }
        if (result.refresh_button) update_load_older_button();
    }

    private void append_entries(CardHistoryEntry[] entries) {
        foreach (var entry in entries) {
            var row = new HistoryEntryRow(entry);
            row.save_activated.connect((save) => { select_save(entry, save); });
            timeline.append(row);
        }
        update_timeline_lanes();
    }

    private void update_timeline_lanes() {
        HistoryEntryRow[] rows = {};
        HistoryLaneNode[] nodes = {};
        var names = new HistoryNames();
        var index = 0;
        while (true) {
            var row = timeline.get_row_at_index(index++);
            if (row == null) break;
            var history_row = row as HistoryEntryRow;
            if (history_row != null) {
                rows += history_row;
                names.record(history_row.entry.author_label, history_row.entry.attribution);
                nodes += new HistoryLaneNode(
                    history_row.entry.last_oid, history_row.entry.visible_parent_oids
                );
            }
        }
        var graph = HistoryLaneAssigner.compute(nodes, HistoryLaneParentRule.AS_GIVEN);
        for (int row_index = 0; row_index < rows.length; row_index++) {
            var row = rows[row_index];
            var item = row.entry;
            row.meta.label = HistoryPresenter.entry_meta(item) + names.suffix(item.author_label, item.attribution);
            rows[row_index].update_lane(graph.layouts[row_index], graph.lane_count);
        }
    }

    private void select_save(CardHistoryEntry group, CardHistorySave save) {
        var entry = HistoryPresenter.entry_for_save(group, save);
        set_default_comparison_mode(entry);
        request_comparison(entry);
        version_opened();
    }

    private string? selected_detail_oid() {
        var row = timeline.get_selected_row() as HistoryEntryRow;
        return HistoryPresenter.detail_oid(controller.detail_entry, row != null ? row.entry : null);
    }

    private void update_load_older_button() {
        load_older_button.set_label(HistoryPresenter.load_older_label(controller.scan_limited));
        load_older_button.set_sensitive(controller.next_cursor != null);
        load_older_button.set_visible(controller.next_cursor != null);
    }

    private void render_diff(CardHistoryComparison comparison) {
        var buffer = diff_view.get_buffer();
        buffer.set_text("");
        var lines = HistoryPresenter.shown_lines(comparison);
        var tag_lines = lines.length - comparison.lines.length;
        tag_text_length = 0;
        for (var i = 0; i < tag_lines; i++) {
            tag_text_length += HistoryPresenter.diff_line_text(lines[i]).char_count();
        }
        copy_as_card_button.set_sensitive(tag_lines == 0 || comparison.lines.length > 0);
        copy_text_button.set_sensitive(true);
        if (lines.length == 0) {
            buffer.set_text(HistoryPresenter.DIFF_EMPTY_TEXT);
            return;
        }
        foreach (var line in lines) {
            Gtk.TextIter end;
            buffer.get_end_iter(out end);
            var rendered = HistoryPresenter.diff_line_text(line);
            switch (HistoryPresenter.diff_line_kind(line)) {
                case HistoryDiffLineKind.ADDED:
                    buffer.insert_with_tags(ref end, rendered, -1, diff_added_tag);
                    break;
                case HistoryDiffLineKind.REMOVED:
                    buffer.insert_with_tags(ref end, rendered, -1, diff_removed_tag);
                    break;
                default:
                    buffer.insert(ref end, rendered, -1);
                    break;
            }
        }
    }

    private void render_version(CardHistoryVersion version) {
        tag_text_length = 0;
        copy_as_card_button.set_sensitive(true);
        copy_text_button.set_sensitive(true);
        diff_view.get_buffer().set_text(HistoryPresenter.version_text(version));
    }

    private void update_git_details(CardHistoryEntry entry) {
        apply_git_details(HistoryPresenter.git_details(entry));
        if (entry.saves.length == 0) return;
        var last = entry.saves[entry.saves.length - 1];
        if (entry.attribution?.state == "mixed") {
            contributor.append(new Gtk.Label("Choose an exact save to inspect its contributor.") {
                xalign = 0.0f, wrap = true
            });
            return;
        }
        append_contributor(contributor, last.attribution, entry.author_name,
                           entry.author_email, last.authored_at, last.oid, entry.saves.length > 1);
    }

    private void append_contributor(Gtk.Box box, HistoryAttribution? match, string name,
                                    string email, int64 authored_at, string oid, bool grouped = false) {
        var project = selected_project();
        var evidence_api = api as IHistoryEvidenceApi;
        if (match == null || project == null || evidence_api == null ||
                (match.state != "ambiguous" && (match.state != "resolved" || match.identity_id == ""))) return;
        var text = match.state == "ambiguous" ? "Review competing claims" : "View contributor";
        if (grouped) text += " for latest save";
        var button = new Gtk.Button.with_label(text) { halign = Gtk.Align.START };
        button.clicked.connect((source) => {
            var parent = source.get_root() as Gtk.Window;
            if (parent == null) return;
            var window = new HistoryContributorWindow((!) parent, (!) evidence_api, ((!) project).project_id,
                                                      (!) match, name, email, authored_at, oid);
            // Dismiss the evidence if a refresh removes this save.
            source.unmap.connect(window.destroy);
            window.present();
            // Otherwise the first line gets the focus, and all of it is selected.
            window.set_focus(null);
        });
        box.append(button);
    }

    private void apply_git_details(HistoryGitDetails details) {
        while (contributor.get_first_child() != null) contributor.remove(contributor.get_first_child());
        copy_as_card_button.set_sensitive(false);
        copy_text_button.set_sensitive(false);
        git_oid_label.set_text(details.oid_text);
        git_parents_label.set_text(details.parents_text);
        git_author_label.set_text(details.author_text);
        git_authored_label.set_text(details.authored_text);
        git_committed_label.set_text(details.committed_text);
        git_message_label.set_text(details.message_text);
        copy_commit_button.set_sensitive(details.has_save);
    }

    private void confirm_restore_selected_version() {
        var entry = controller.detail_entry;
        var card = selected_card();
        if (card == null || !HistoryPresenter.can_restore(entry, controller.captured_head_oid)) return;
        var root_window = (version_widget != null ? ((!) version_widget).get_root() : null) as Gtk.Window;
        if (root_window == null) return;
        var dialog = new Adw.AlertDialog(
            "Restore this card version?",
            "Restore \"%s\" to the selected saved version? Your current saved version will remain in History and can be restored again later."
                .printf(card.title)
        );
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("restore", "Restore version");
        dialog.set_response_appearance("restore", Adw.ResponseAppearance.SUGGESTED);
        var oid = ((!) entry).last_oid;
        var project_id = card.project_id;
        var card_id = card.card_id;
        dialog.response.connect((response) => {
            if (response != "restore") return;
            // The commit belongs to the card the dialog was opened for; if the selection has moved
            // on, restoring it would write that version into a different card.
            var current = selected_card();
            if (current == null || ((!) current).card_id != card_id
                || ((!) current).project_id != project_id) return;
            restore_selected_version.begin(oid);
        });
        dialog.present(root_window);
    }

    internal async void restore_selected_version(string oid) {
        var history_api = api as IHistoryApi;
        var plan = controller.plan_restore(scope, history_api != null, oid);
        if (plan == null) return;
        restore_version_button.set_sensitive(false);
        var result = yield controller.restore_version((!) history_api, scope, (!) plan);
        switch (result.outcome) {
            case HistoryRestoreOutcome.RESTORED:
                debug_log_requested((!) result.debug_line);
                apply_detail(HistoryPresenter.restored_detail());
                restore_succeeded(result.project_id, result.card_id);
                queue_refresh();
                break;
            case HistoryRestoreOutcome.SELECTION_CHANGED:
                break;
            default:
                error_reported("Could not restore this version", (!) result.error_message);
                debug_log_requested((!) result.debug_line);
                restore_version_button.set_sensitive(result.restore_enabled);
                break;
        }
    }

    private void copy_detail_text() {
        copy_to_clipboard(detail_text());
    }

    private void copy_detail_as_card() {
        var project = selected_project();
        var card = selected_card();
        var entry = controller.detail_entry;
        if (project == null || card == null || entry == null) return;
        // A "#tag" in a card's text is a tag of that card, so the ones that changed aren't copied.
        var text = detail_text(tag_text_length);
        if (text.length == 0) return;
        var title = HistoryPresenter.copied_card_title(project, card, (!) entry);
        copy_as_card_requested(title, text);
        debug_log_requested(HistoryPresenter.copy_as_card_debug(((!) entry).last_oid, text.length));
    }

    private string detail_text(int skip = 0) {
        var buffer = diff_view.get_buffer();
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        buffer.get_iter_at_offset(out start, skip);
        return buffer.get_text(start, end, false);
    }

    private void copy_commit_id() {
        var oid = HistoryPresenter.commit_id_to_copy(controller.detail_entry);
        if (oid == null) return;
        copy_to_clipboard((!) oid);
    }

    private void copy_to_clipboard(string text) {
        if (text.length == 0) return;
        if (!clipboard.set_text(text)) {
            error_reported("Clipboard unavailable", "No display available.");
            return;
        }
        history_text_copied(text);
        debug_log_requested(HistoryPresenter.copied_debug(text.length));
    }

    // Reviewed plans can push the last delegated assignment onto an older page.
    // Read only the local index until we find its exact ID, then inspect just that row.
    private async AssistantAssignment? find_assignment(IAssignmentHistoryApi client, string project_id,
                                                       string id, uint serial) throws Error {
        string cursor = "";
        var seen = new Gee.HashSet<string>();
        do {
            if (!seen.add(cursor)) throw new ApiError.PROTOCOL("Repeated assignment history cursor");
            var page = yield client.list_assignments(project_id, cursor);
            if (!controller.is_current(serial)) return null;
            foreach (var entry in page.entries) {
                if (entry.assignment_id == id) return entry;
            }
            cursor = page.next_cursor;
        } while (cursor != "");
        return null;
    }

    private async void load_assignments(string project_id, uint serial, string cursor = "") {
        var client = api as IAssignmentHistoryApi;
        load_older_project_button.set_sensitive(false);
        try {
            if (client == null) throw new IOError.NOT_SUPPORTED("Assignment history is unavailable.");
            var focus = focused_assignment;
            if (focus != null) {
                var entry = yield find_assignment(client, project_id, focus, serial);
                if (!controller.is_current(serial)) return;
                clear_project_rows();
                if (entry != null) append_assignment(project_id, entry, serial, true);
            } else {
                var page = yield client.list_assignments(project_id, cursor);
                if (!controller.is_current(serial)) return;
                if (cursor == "") clear_project_rows();
                foreach (var entry in page.entries) append_assignment(project_id, entry, serial);
                assignment_cursor = page.next_cursor;
            }
            if (project_timeline.get_first_child() == null) {
                var message = focus != null ? "This assignment is unavailable on this device."
                                            : "No Assistant assignments recorded on this device.";
                project_timeline.append(new Gtk.Label(message) {
                    margin_top = 12, margin_bottom = 12, wrap = true
                });
            }
            content_stack.set_visible_child_name("project");
        } catch (Error e) {
            if (!controller.is_current(serial)) return;
            if (cursor == "") {
                clear_project_rows();
                project_timeline.append(new Gtk.Label("Assignment history unavailable on this device.") {
                    margin_top = 12, margin_bottom = 12, wrap = true
                });
                content_stack.set_visible_child_name("project");
            }
            error_reported("Failed to load Assistant assignments", e.message);
        }
        load_older_project_button.set_visible(assignment_cursor != "");
        load_older_project_button.set_sensitive(assignment_cursor != "");
    }

    private void append_assignment(string project_id, AssistantAssignment entry, uint serial, bool expand = false) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4) {
            margin_top = 10, margin_bottom = 10, margin_start = 12, margin_end = 12
        };
        var heading = new Gtk.Label(ProjectHistoryPresenter.assignment_summary(entry)) {
            xalign = 0, wrap = true
        };
        heading.add_css_class("heading");
        box.append(heading);
        if (entry.changes.length > 0) {
            var meta = new Gtk.Label("%s · Approved by %s · %s".printf(
                entry.assistant, entry.approved_by, HistoryPresenter.format_when(entry.approved_at)
            )) { xalign = 0, wrap = true };
            meta.add_css_class("dim-label");
            meta.add_css_class("caption");
            box.append(meta);
        }
        var details = new Gtk.Expander(entry.delegation_status == "" ? "Inspect assignment" : "Inspect changes");
        var body = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) { margin_start = 10, margin_top = 6 };
        var id = git_detail_label();
        id.set_text("Assignment " + entry.assignment_id);
        id.add_css_class("caption");
        body.append(id);
        var panel = new UndoPanel(this, project_id, entry, serial);
        body.append(panel);
        if (entry.delegation_status != "") {
            details.notify["expanded"].connect((obj, pspec) => {
                if (((Gtk.Expander) obj).get_expanded()) panel.inspect_changes.begin();
            });
        }
        details.set_child(body);
        box.append(details);
        project_timeline.append(box);
        if (expand) details.set_expanded(true);
    }

    // Each entry owns its selection until confirmation or cancellation. Keep
    // the save IDs across the asynchronous preview, independent of the widgets.
    private class UndoPanel : Gtk.Box {
        private weak HistoryToolView view;
        private string project_id;
        private AssistantAssignment entry;
        private uint serial;
        private Gtk.Box actions = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        private Gtk.Box review = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        private Gtk.Button selected = new Gtk.Button.with_label("Undo selected…") { sensitive = false };
        private Gtk.Button confirm = new Gtk.Button.with_label("Confirm undo");
        private Gee.ArrayList<Gtk.CheckButton> choices = new Gee.ArrayList<Gtk.CheckButton>();
        private Gee.ArrayList<Gtk.CheckButton> creations = new Gee.ArrayList<Gtk.CheckButton>();
        private string[] saves = {};
        private string preview = "";
        private bool ready = false;
        private bool busy = false;

        public UndoPanel(HistoryToolView view, string project_id, AssistantAssignment entry, uint serial) {
            Object(orientation: Gtk.Orientation.VERTICAL, spacing: 4);
            this.view = view;
            this.project_id = project_id;
            this.entry = entry;
            this.serial = serial;
            if (entry.delegation_status != "") return;
            foreach (var change in entry.changes) append_change(this, change);
            add_actions();
        }

        // Fetch only the selected assignment (at most 16 notes). Derive the groups
        // from the original saves so later renames and retagging cannot change them.
        public async void inspect_changes() {
            if (get_first_child() != null || view == null || !view.controller.is_current(serial)) return;
            var loading = new Gtk.Label("Reading saved changes…") { xalign = 0 };
            bool unavailable = false;
            append(loading);
            var client = view.api as IHistoryApi;
            var metadata = view.api as ICardReferenceApi;
            var groups = new Gee.HashMap<string, Gtk.Box>();
            var other = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            foreach (var change in entry.changes) {
                CardHistoryComparison? saved = null;
                string current_title = "";
                string source = change.source_id == "" ? change.card_id : change.source_id;
                string heading_text = "";
                if (client != null && change.saved() && change.card_id != "" && change.commit_oid != "") {
                    try {
                        var comparison = yield client.compare_card_history(
                            project_id, change.card_id, null, change.commit_oid, "change"
                        );
                        if (view == null || !view.controller.is_current(serial) || client != (view.api as IHistoryApi))
                            return;
                        var oid = change.commit_oid;
                        if (comparison.to_version.oid == oid && comparison.to_version.exists) {
                            if (change.kind == "tag" && comparison.added_tags.length == 1 &&
                                comparison.removed_tags.length == 0) {
                                heading_text = "#" + comparison.added_tags[0];
                                saved = comparison;
                            } else if ((change.kind == "link" || change.source_id != "") && change.target_id != "" &&
                                       change.card_id != change.target_id) {
                                // Read both ends at this exact save. A later rename must not relabel it.
                                var target = yield client.compare_card_history(
                                    project_id, change.target_id, oid, oid, "since"
                                );
                                if (target.to_version.oid == oid && target.to_version.exists) {
                                    string group = change.kind == "create" ? "Summaries under" : "Links to";
                                    heading_text = "%s “%s” · %s".printf(group, target.to_version.title, change.target_id);
                                    saved = comparison;
                                }
                            }
                        }
                    } catch (Error e) {
                        unavailable = true;
                    }
                } else if (metadata != null && source != "" && change.commit_oid == "" &&
                           !change.saved() && change.status != "uncertain") {
                    // Skipped notes have no saved title. Label today's name separately.
                    try {
                        var card = yield metadata.get_card_metadata(project_id, source);
                        current_title = card.title;
                    } catch (Error e) {
                        // The ID still identifies a note that is no longer available.
                    }
                }
                if (view == null || client != (view.api as IHistoryApi) ||
                    metadata != (view.api as ICardReferenceApi) || !view.controller.is_current(serial)) return;
                if (saved == null) {
                    append_change(other, change, null, current_title);
                    continue;
                }
                if (!groups.has_key(heading_text)) {
                    var group = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
                    var heading = new Gtk.Label(heading_text) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
                    heading.add_css_class("heading");
                    group.append(heading);
                    groups[heading_text] = group;
                    append(group);
                }
                append_change(groups[heading_text], change, saved);
            }
            remove(loading);
            if (unavailable) {
                var retry = new Gtk.Button.with_label("Some saves could not load. Refresh History");
                retry.clicked.connect(view.queue_refresh);
                append(retry);
            }
            if (other.get_first_child() != null) {
                var heading = new Gtk.Label("Other outcomes") { xalign = 0 };
                heading.add_css_class("heading");
                other.prepend(heading);
                append(other);
            }
            add_actions();
        }

        private void append_change(Gtk.Box group, AssignmentChange change, CardHistoryComparison? saved = null,
                                   string current_title = "") {
            var row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
            if (change.saved() && change.commit_oid != "" && change.undo_status != "undone" &&
                change.undo_status != "uncertain") {
                var check = new Gtk.CheckButton() { valign = Gtk.Align.START };
                check.set_data<string>("save", change.commit_oid);
                check.set_tooltip_text("Select " + ProjectHistoryPresenter.assignment_operation(change.kind) +
                                       " · " + HistoryPresenter.short_oid(change.commit_oid));
                check.toggled.connect(update_buttons);
                choices.add(check);
                row.append(check);
            }
            var operation = new Gtk.Box(Gtk.Orientation.VERTICAL, 4) { hexpand = true };
            string? known_diff = null;
            if (saved != null) {
                string name = saved.to_version.title;
                if (name.strip() == "") name = change.card_id;
                else if (change.kind == "link" || change.source_id != "") name += " · " + change.card_id;
                operation.append(new Gtk.Label(name) { xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR });
                known_diff = ProjectHistoryPresenter.assignment_diff(saved);
                if (change.kind == "link") known_diff += "\nLink target " + change.target_id;
            } else if (current_title.strip() != "") {
                operation.append(new Gtk.Label("Current title · " + current_title) {
                    xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
                });
            }
            if (change.source_id != "") {
                string details = "Source · " + change.source_id;
                if (saved == null) details += " → " + change.target_id;
                operation.append(new Gtk.Label(details) {
                    xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
                });
            }
            if (entry.delegation_status != "" && change.kind == "link" && saved == null)
                operation.append(new Gtk.Label(change.card_id + " → " + change.target_id) {
                    xalign = 0, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, selectable = true
                });
            view.append_assignment_step(operation, project_id, change, false, serial, known_diff);
            if (change.undo_status != "") view.append_assignment_step(operation, project_id, change, true, serial);
            row.append(operation);
            group.append(row);
        }

        private void add_actions() {
            if (entry.delegation_status == "running" || entry.delegation_status == "locked") {
                append(new Gtk.Label("Stop this assignment before undoing changes.") { wrap = true, xalign = 0 });
                return;
            }
            if (choices.is_empty) return;
            var all = new Gtk.Button.with_label("Undo assignment…");
            selected.clicked.connect(() => { start_preview(false); });
            all.clicked.connect(() => { start_preview(true); });
            confirm.add_css_class("destructive-action");
            confirm.clicked.connect(() => { request.begin(true); });
            actions.append(selected);
            actions.append(all);
            append(actions);
            append(review);
        }

        private static string[] checked(Gee.ArrayList<Gtk.CheckButton> buttons, bool all = false) {
            string[] ids = {};
            foreach (var button in buttons) {
                if (all || button.active) ids += button.get_data<string>("save");
            }
            return ids;
        }

        private void update_buttons() {
            selected.sensitive = checked(choices).length > 0;
            confirm.sensitive = ready || checked(creations).length > 0;
        }

        private void start_preview(bool all) {
            if (busy || !actions.visible) return;
            saves = checked(choices, all);
            request.begin(false);
        }

        private void clear_review() {
            while (review.get_first_child() != null) review.remove(review.get_first_child());
            creations.clear();
            ready = false;
            preview = "";
        }

        private void cancel_preview() {
            clear_review();
            actions.visible = true;
            foreach (var check in choices) check.sensitive = true;
        }

        private async void request(bool confirming) {
            if (busy || saves.length == 0 || view == null || !view.tool_visible ||
                !view.controller.is_current(serial)) return;
            var client = view.api as IAssignmentHistoryApi;
            if (client == null || (confirming && (preview == "" || !confirm.sensitive))) return;
            busy = true;
            actions.visible = false;
            foreach (var check in choices) check.sensitive = false;
            var token = preview;
            var trash = checked(creations);
            clear_review();
            review.append(new Gtk.Label(confirming ? "Undoing changes…" : "Checking saved versions…"));
            try {
                var report = yield client.undo_assignment(project_id, entry.assignment_id, saves, token, trash);
                if (view == null || client != (view.api as IAssignmentHistoryApi)) return;
                if (confirming) {
                    foreach (var item in report.changes) {
                        if (item.status == "undone") {
                            view.assignment_undone(project_id);
                            break;
                        }
                    }
                }
                if (view.controller.is_current(serial)) show_report(report, confirming);
            } catch (Error e) {
                if (view == null || !view.controller.is_current(serial)) return;
                view.error_reported(confirming ? "Could not confirm undo. Check History before retrying."
                                               : "Could not preview undo", e.message);
                view.queue_refresh();
            } finally {
                busy = false;
            }
        }

        private void show_report(AssignmentUndo report, bool confirming) {
            clear_review();
            var heading = new Gtk.Label(confirming ? "Undo results" : "Preview undo") { xalign = 0 };
            heading.add_css_class("heading");
            review.append(heading);
            foreach (var item in report.changes) {
                foreach (var change in entry.changes) {
                    if (change.commit_oid != item.commit_oid) continue;
                    var description = ProjectHistoryPresenter.undo_description(entry, change, item);
                    if (item.status == "trash" && !confirming) {
                        var check = new Gtk.CheckButton();
                        check.child = new Gtk.Label(description) { wrap = true, xalign = 0 };
                        check.set_data<string>("save", change.commit_oid);
                        check.toggled.connect(update_buttons);
                        creations.add(check);
                        review.append(check);
                    } else {
                        if (item.status == "ready") ready = true;
                        review.append(new Gtk.Label(description) { xalign = 0, wrap = true, selectable = true });
                        if (item.status == "changed" && report.head_oid != "")
                            view.append_later_changes(review, project_id, change, report.head_oid, serial);
                    }
                    break;
                }
            }
            if (confirming) {
                var done = new Gtk.Button.with_label("Refresh History");
                done.clicked.connect(view.queue_refresh);
                review.append(done);
                return;
            }
            var cancel = new Gtk.Button.with_label("Cancel");
            cancel.clicked.connect(cancel_preview);
            review.append(cancel);
            preview = report.preview;
            update_buttons();
            if (preview != "" && (ready || !creations.is_empty)) review.append(confirm);
        }
    }

    private void append_later_changes(Gtk.Box review, string project_id, AssignmentChange change,
                                      string head_oid, uint serial) {
        var expander = new Gtk.Expander("Compare later changes");
        expander.notify["expanded"].connect((obj, pspec) => {
            var row = (Gtk.Expander) obj;
            if (!row.get_expanded() || row.get_child() != null || !controller.is_current(serial)) return;
            var diff = git_detail_label();
            diff.set_text("Loading comparison…");
            row.set_child(diff);
            show_assignment_save.begin(project_id, change, head_oid, serial, diff, change.commit_oid);
        });
        review.append(expander);
    }

    private void append_assignment_step(Gtk.Box body, string project_id, AssignmentChange change,
                                        bool undo, uint serial, string? known_diff = null) {
        var status = undo ? change.undo_status : change.status;
        var oid = undo ? change.undo_oid : change.commit_oid;
        var title = ProjectHistoryPresenter.assignment_operation(change.kind);
        var outcome = ProjectHistoryPresenter.assignment_outcome(status);
        var label = (undo ? "Undo · " : "") + title + " · " + outcome;
        if (oid == "") {
            if (undo ? status == "undone" : change.saved()) label += " · Git save unavailable";
            if (change.card_id != "") label += " · " + change.card_id;
            body.append(new Gtk.Label(label) { xalign = 0, wrap = true, selectable = true });
            return;
        }
        var save = new Gtk.Expander(label + " · " + HistoryPresenter.short_oid(oid));
        // Read only the requested save, even when the card has since been edited.
        save.notify["expanded"].connect((obj, pspec) => {
            var row = (Gtk.Expander) obj;
            if (!row.get_expanded() || row.get_child() != null || !controller.is_current(serial)) return;
            var content = new Gtk.Box(Gtk.Orientation.VERTICAL, 3) { margin_start = 10 };
            var meta = git_detail_label();
            meta.set_text("Git " + oid + "\nCard " + change.card_id);
            meta.add_css_class("caption");
            content.append(meta);
            var diff = git_detail_label();
            diff.set_text("Loading save…");
            content.append(diff);
            row.set_child(content);
            if (known_diff != null) diff.set_text((!) known_diff);
            else if (change.card_id == "") diff.set_text("Card ID unavailable. Check the Git save in project history.");
            else show_assignment_save.begin(project_id, change, oid, serial, diff);
        });
        body.append(save);
    }

    private async void show_assignment_save(string project_id, AssignmentChange change,
                                           string oid, uint serial, Gtk.Label diff, string? from_oid = null) {
        var client = api as IHistoryApi;
        string text = "This Git save is unavailable.";
        if (client != null) {
            try {
                var comparison = yield client.compare_card_history(project_id, change.card_id, from_oid, oid,
                                                                  from_oid == null ? "change" : "since");
                if (!controller.is_current(serial)) return;
                if (comparison.to_version.oid == oid && (from_oid == null || comparison.from_version.oid == from_oid) &&
                    (comparison.to_version.exists || comparison.from_version.exists)) {
                    text = ProjectHistoryPresenter.assignment_diff(comparison);
                    if (from_oid == null && change.target_id != "") {
                        var target = yield client.compare_card_history(project_id, change.target_id, oid, oid, "since");
                        if (target.to_version.oid == oid && target.to_version.exists)
                            text += "\n→ " + target.to_version.title;
                    }
                }
            } catch (Error e) {
                // Never substitute current text for an inaccessible version.
            }
        }
        if (from_oid == null && change.target_id != "") text += "\nLink target " + change.target_id;
        if (controller.is_current(serial)) diff.set_text(text);
    }

    private async void load_older_project() {
        var serial = project_serial;
        if (project_kind_filter.get_selected() == ASSIGNMENT_FILTER) {
            var current = selected_project();
            if (current != null && assignment_cursor != "")
                yield load_assignments(current.project_id, serial, assignment_cursor);
            return;
        }
        var history_api = api as IProjectHistoryApi;
        var project = selected_project();
        var cursor = controller.plan_load_older_project(history_api != null, project);
        if (cursor == null) return;
        load_older_project_button.set_sensitive(false);
        var result = yield controller.load_older_project(
            (!) history_api, ((!) project).project_id, (!) cursor, selected_project_kind()
        );
        if (!controller.is_current(serial)) return;
        if (result.error_message != null) {
            error_reported("Failed to load older project activity", (!) result.error_message);
        } else {
            append_project_activities(((!) result.page).activities);
        }
        update_load_older_project_button();
    }

    private void update_load_older_project_button() {
        load_older_project_button.set_visible(controller.project_next_cursor != null);
        load_older_project_button.set_sensitive(controller.project_next_cursor != null);
    }

    private void render_project_activities(ProjectHistoryActivity[] activities) {
        clear_project_rows();
        append_project_activities(activities);
    }

    private Gtk.Button project_history_link(string text) {
        var item = new Gtk.Button.with_label(text);
        item.add_css_class("flat");
        item.add_css_class("caption");
        item.set_halign(Gtk.Align.START);
        return item;
    }

    private void append_project_activities(ProjectHistoryActivity[] activities) {
        foreach (var activity in activities) {
            var presentation = ProjectHistoryPresenter.present(activity);
            var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 3);
            box.set_margin_top(8);
            box.set_margin_bottom(8);
            box.set_margin_start(10);
            box.set_margin_end(10);
            var title = new Gtk.Label(presentation.title) { xalign = 0.0f, wrap = true };
            title.add_css_class("heading");
            box.append(title);
            var meta = new Gtk.Label(presentation.meta) {
                xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
            };
            meta.add_css_class("dim-label");
            meta.add_css_class("caption");
            box.append(meta);
            var details = new Gtk.Expander("Git details");
            var info = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            var record = git_detail_label();
            record.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
            record.set_text("Author: %s <%s>\nAuthored: %s\nCommit: %s".printf(
                activity.author_name, activity.author_email,
                HistoryPresenter.exact_time(activity.authored_at), activity.oid));
            info.append(record);
            append_contributor(info, activity.attribution, activity.author_name, activity.author_email,
                               activity.authored_at, activity.oid);
            details.set_child(info);
            box.append(details);
            if (presentation.unknown_text != null) {
                var unknown = new Gtk.Label((!) presentation.unknown_text) { xalign = 0.0f };
                unknown.add_css_class("dim-label");
                unknown.add_css_class("caption");
                box.append(unknown);
            }
            if (presentation.affected_label != null) {
                var affected = new Gtk.Expander((!) presentation.affected_label);
                var affected_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
                foreach (var project_item in presentation.items) {
                    switch (project_item.item_kind) {
                        case ProjectHistoryItemKind.CARD: {
                            var card_id = (!) project_item.target_id;
                            var item = project_history_link(project_item.text);
                            item.clicked.connect(() => { project_history_card_open_requested(card_id); });
                            affected_box.append(item);
                            break;
                        }
                        case ProjectHistoryItemKind.RESOURCE: {
                            var resource_id = (!) project_item.target_id;
                            var item = project_history_link(project_item.text);
                            item.clicked.connect(() => { project_history_resource_open_requested(resource_id); });
                            affected_box.append(item);
                            break;
                        }
                        case ProjectHistoryItemKind.AI_THREAD: {
                            var thread_id = (!) project_item.target_id;
                            var item = project_history_link(project_item.text);
                            item.clicked.connect(() => { project_history_ai_thread_open_requested(thread_id); });
                            affected_box.append(item);
                            break;
                        }
                        default: {
                            var item = new Gtk.Label(project_item.text) {
                                xalign = 0.0f, selectable = true, wrap = true
                            };
                            item.add_css_class("caption");
                            if (project_item.dimmed) item.add_css_class("dim-label");
                            affected_box.append(item);
                            break;
                        }
                    }
                }
                affected.set_child(affected_box);
                box.append(affected);
            }
            var row = new ProjectHistoryActivityRow(activity, box, meta);
            project_timeline.append(row);
        }
        if (activities.length == 0 && project_timeline.get_first_child() == null) {
            var row = new Gtk.ListBoxRow();
            row.set_child(new Gtk.Label(ProjectHistoryPresenter.EMPTY_TEXT) {
                xalign = 0.0f, margin_top = 12, margin_bottom = 12, margin_start = 12
            });
            project_timeline.append(row);
        }
        update_project_timeline_lanes();
    }

    private void update_project_timeline_lanes() {
        ProjectHistoryActivityRow[] rows = {};
        HistoryLaneNode[] nodes = {};
        var names = new HistoryNames();
        var index = 0;
        while (true) {
            var row = project_timeline.get_row_at_index(index++);
            if (row == null) break;
            var activity_row = row as ProjectHistoryActivityRow;
            if (activity_row != null) {
                rows += activity_row;
                names.record(activity_row.activity.author_label, activity_row.activity.attribution);
                nodes += new HistoryLaneNode(activity_row.activity.oid, activity_row.activity.parent_oids);
            }
        }
        var graph = HistoryLaneAssigner.compute(nodes, HistoryLaneParentRule.LISTED_ONLY);
        for (int row_index = 0; row_index < rows.length; row_index++) {
            var row = rows[row_index];
            var item = row.activity;
            row.meta.label = row.description + names.suffix(item.author_label, item.attribution);
            rows[row_index].update_lane(graph.layouts[row_index], graph.lane_count);
        }
    }

    private void clear_project_rows() {
        Gtk.Widget? child = project_timeline.get_first_child();
        while (child != null) {
            var next = child.get_next_sibling();
            project_timeline.remove(child);
            child = next;
        }
    }

    private void clear_project_timeline() {
        clear_project_rows();
        controller.reset_project_timeline();
        update_load_older_project_button();
    }

    private void clear_timeline_rows() {
        Gtk.Widget? child = timeline.get_first_child();
        while (child != null) {
            var next = child.get_next_sibling();
            timeline.remove(child);
            child = next;
        }
    }

    // Forgets the shown comparison so nothing from the previous card (git details, copy and restore
    // buttons, the diff) is left acting on it.
    private void clear_detail_state() {
        controller.detail_entry = null;
        detail_card_id = null;
        restore_version_button.set_sensitive(false);
        apply_git_details(HistoryPresenter.no_git_details());
        diff_view.get_buffer().set_text("");
    }

    private void clear_timeline() {
        clear_timeline_rows();
        controller.reset_card_timeline();
        clear_detail_state();
        update_load_older_button();
    }
}

}
