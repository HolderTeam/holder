namespace HolderLinux {

public class TagsToolView : Object, IToolShellAdapter {
    private IHolderApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection? card_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Box actions_bar; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SearchEntry search_entry; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Stack content_stack; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.FlowBox card_tags_box; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.FlowBox cloud_box; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label suggested_heading; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.FlowBox suggested_box; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint suggestions_serial = 0;
    private string? tagged_card_id = null; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private string? suggested_card_id = null; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gee.ArrayList<string> shown_suggestions = new Gee.ArrayList<string>(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label card_tags_empty; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label cloud_empty; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label results_title; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ListBox results_list; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label results_empty; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gee.ArrayList<TagCount> all_tags = new Gee.ArrayList<TagCount>(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint refresh_serial = 0;
    private uint results_serial = 0;
    private ulong project_notify_id = 0;
    private ulong card_notify_id = 0;
    private bool tool_visible = false;
    private string? pending_tag; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public Gtk.Widget widget { get; private set; }
    public string tool_id { owned get { return "tags"; } }
    public string tool_label { owned get { return "Tags"; } }

    public signal void card_open_requested(string card_id);
    public signal void error_reported(string title, string details);

    public TagsToolView() {
        widget = build_ui();
    }

    public Gtk.Widget get_content_widget() { return widget; }
    public Gtk.Widget? get_actions_widget() { return actions_bar; }

    public void set_api_client(IHolderApi? api) {
        this.api = api;
        queue_refresh();
    }

    public void bind_context(Gtk.SingleSelection project_selection,
                             Gtk.SingleSelection card_selection) {
        if (this.project_selection != null && project_notify_id != 0) {
            this.project_selection.disconnect(project_notify_id);
        }
        if (this.card_selection != null && card_notify_id != 0) {
            this.card_selection.disconnect(card_notify_id);
        }
        this.project_selection = project_selection;
        this.card_selection = card_selection;
        project_notify_id = project_selection.notify["selected-item"].connect(() => {
            // The listed cards belong to the previous project, so they must not stay on screen.
            leave_stale_results();
            clear_suggested_tags();
            clear_card_tags();
            queue_refresh();
        });
        card_notify_id = card_selection.notify["selected-item"].connect(() => {
            // The tags and suggestions are the last card's: they go now, not when the new card
            // loads. A save refills the card list, which leaves nothing selected for a moment:
            // that isn't a change of card, and leaving the card for good clears them in the refresh.
            var card = selected_card();
            if (card != null && ((!) card).card_id != suggested_card_id) {
                clear_suggested_tags();
            }
            if (card != null && ((!) card).card_id != tagged_card_id) {
                clear_card_tags();
            }
            queue_refresh();
        });
        queue_refresh();
    }

    public void set_tool_visible(bool visible) {
        tool_visible = visible;
        if (visible) {
            queue_refresh();
        }
    }

    public void show_tag(string tag) {
        var normalized = tag.down().strip();
        if (normalized.has_prefix("#")) {
            normalized = normalized.substring(1);
        }
        if (normalized.length == 0) {
            return;
        }
        if (!tool_visible || api == null || selected_project() == null) {
            pending_tag = normalized;
            return;
        }
        pending_tag = null;
        show_tag_results.begin(normalized);
    }

    public ToolScopeSnapshot get_scope_snapshot(Project? selected_project,
                                                 CardSummary? selected_card) {
        return ToolScopePresenter.snapshot(tool_id, tool_label, selected_project, selected_card);
    }

    public async bool navigate_to_projects_root(string? selected_project_id) {
        show_overview();
        return true;
    }

    public async bool navigate_to_project_root(string project_id) {
        show_overview();
        return true;
    }

    public async bool navigate_to_card(string card_id) {
        show_overview();
        return true;
    }

    private Gtk.Widget build_ui() {
        actions_bar = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        search_entry = new Gtk.SearchEntry();
        search_entry.set_placeholder_text("Filter tags…");
        search_entry.set_hexpand(true);
        search_entry.search_changed.connect(() => { rebuild_cloud(); });
        actions_bar.append(search_entry);

        var refresh_button = new Gtk.Button.from_icon_name("view-refresh-symbolic");
        refresh_button.set_tooltip_text("Refresh tags");
        refresh_button.clicked.connect(() => { queue_refresh(); });
        actions_bar.append(refresh_button);

        content_stack = new Gtk.Stack();
        content_stack.set_transition_type(Gtk.StackTransitionType.SLIDE_LEFT_RIGHT);
        content_stack.set_vexpand(true);
        content_stack.add_named(build_overview(), "overview");
        content_stack.add_named(build_results(), "results");
        content_stack.set_visible_child_name("overview");
        return content_stack;
    }

    private Gtk.Widget build_overview() {
        var content = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        content.set_margin_top(12);
        content.set_margin_bottom(12);
        content.set_margin_start(12);
        content.set_margin_end(12);

        var card_heading = new Gtk.Label("On this card") { xalign = 0.0f };
        card_heading.add_css_class("heading");
        content.append(card_heading);
        card_tags_box = new_flow_box();
        content.append(card_tags_box);
        card_tags_empty = new Gtk.Label("This card has no tags.") { xalign = 0.0f };
        card_tags_empty.add_css_class("dim-label");
        content.append(card_tags_empty);
        // Project tags the card mentions: they arrive after the rest, below them.
        suggested_heading = new Gtk.Label("Suggested") { xalign = 0.0f };
        suggested_heading.add_css_class("caption-heading");
        suggested_heading.add_css_class("dim-label");
        suggested_heading.set_visible(false);
        content.append(suggested_heading);
        suggested_box = new_flow_box();
        suggested_box.set_visible(false);
        content.append(suggested_box);

        var separator = new Gtk.Separator(Gtk.Orientation.HORIZONTAL);
        content.append(separator);
        var cloud_heading = new Gtk.Label("All project tags") { xalign = 0.0f };
        cloud_heading.add_css_class("heading");
        content.append(cloud_heading);
        cloud_box = new_flow_box();
        content.append(cloud_box);
        cloud_empty = new Gtk.Label("No tags in this project yet.") { xalign = 0.0f };
        cloud_empty.add_css_class("dim-label");
        content.append(cloud_empty);

        var scroller = new Gtk.ScrolledWindow();
        scroller.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        scroller.set_vexpand(true);
        scroller.set_child(content);
        return scroller;
    }

    private Gtk.Widget build_results() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        root.set_margin_top(8);
        root.set_margin_bottom(8);
        root.set_margin_start(8);
        root.set_margin_end(8);

        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        var back = new Gtk.Button.from_icon_name("go-previous-symbolic");
        back.set_tooltip_text("Back to tag cloud");
        back.clicked.connect(() => { show_overview(); });
        header.append(back);
        results_title = new Gtk.Label("") { xalign = 0.0f, hexpand = true };
        results_title.add_css_class("heading");
        header.append(results_title);
        root.append(header);

        results_list = new Gtk.ListBox();
        results_list.set_selection_mode(Gtk.SelectionMode.NONE);
        results_list.add_css_class("boxed-list");
        var scroller = new Gtk.ScrolledWindow();
        scroller.set_vexpand(true);
        scroller.set_child(results_list);
        root.append(scroller);
        results_empty = new Gtk.Label("No cards carry this tag.") { xalign = 0.0f };
        results_empty.add_css_class("dim-label");
        results_empty.set_visible(false);
        root.append(results_empty);
        return root;
    }

    private Gtk.FlowBox new_flow_box() {
        var box = new Gtk.FlowBox();
        box.set_orientation(Gtk.Orientation.HORIZONTAL);
        box.set_selection_mode(Gtk.SelectionMode.NONE);
        box.set_column_spacing(6);
        box.set_row_spacing(6);
        box.set_max_children_per_line(12);
        box.set_min_children_per_line(1);
        box.set_homogeneous(false);
        box.set_halign(Gtk.Align.FILL);
        box.set_valign(Gtk.Align.START);
        box.set_hexpand(true);
        return box;
    }

    private void queue_refresh() {
        refresh_serial++;
        if (tool_visible) {
            refresh.begin(refresh_serial);
        }
    }

    private async void refresh(uint serial) {
        var current_api = api;
        var project = selected_project();
        if (current_api == null || project == null) {
            all_tags.clear();
            rebuild_cloud();
            rebuild_card_tags(null);
            clear_suggested_tags();
            leave_stale_results();
            return;
        }
        try {
            var loaded_tags = yield current_api.list_project_tags(project.project_id);
            CardDetail? detail = null;
            var card = selected_card();
            if (card != null) {
                try {
                    detail = yield current_api.get_card(card.project_id, card.card_id);
                } catch (Error e) {
                    // The editor says the card can't be read; the project still has its tags.
                    debug("Could not read the card's tags: %s", e.message);
                }
            }
            if (serial != refresh_serial) {
                return;
            }
            all_tags = loaded_tags;
            TagsPresenter.sort_tags(all_tags);
            rebuild_cloud();
            rebuild_card_tags(detail);
            if (detail != null) {
                load_suggested_tags.begin(project.project_id, (!) detail);
            } else {
                clear_suggested_tags();
            }
            if (pending_tag != null) {
                var selected = (!) pending_tag;
                pending_tag = null;
                yield show_tag_results(selected);
            }
        } catch (Error e) {
            if (serial == refresh_serial) {
                error_reported("Could not load tags", e.message);
            }
        }
    }

    private void clear_suggested_tags() {
        suggestions_serial++;
        suggested_card_id = null;
        shown_suggestions.clear();
        clear_flow_box(suggested_box);
        suggested_heading.set_visible(false);
        suggested_box.set_visible(false);
    }

    // Asks for tags to suggest for [card], and shows them unless another card is shown by then.
    private async void load_suggested_tags(string project_id, CardDetail card) {
        var serial = ++suggestions_serial;
        var current_api = api;
        var suggestions = current_api as ICardSuggestionApi;
        if (current_api == null || suggestions == null) {
            clear_suggested_tags();
            return;
        }
        try {
            var language = yield CardSuggestionsPresenter.primary_language((!) current_api, project_id);
            var found = yield CardSuggestionsPresenter.suggest(
                suggestions, project_id, card.card_id, language, 10, () => serial == suggestions_serial
            );
            if (serial != suggestions_serial || api != current_api) {
                return;
            }
            var tags = CardSuggestionsPresenter.tags_to_show(found.tags, card.tags);
            var labels = new Gee.ArrayList<string>();
            foreach (var tag in tags) {
                labels.add(CardSuggestionsPresenter.tag_label(tag));
            }
            if (suggested_card_id == card.card_id && shown_suggestions.size == labels.size &&
                shown_suggestions.contains_all(labels)) {
                // The same chips stay, so a save doesn't take one from under the pointer. One
                // that was chosen but not added can be chosen again.
                for (var child = suggested_box.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
                    ((!) ((Gtk.FlowBoxChild) (!) child).get_child()).set_sensitive(true);
                }
                return;
            }
            suggested_card_id = card.card_id;
            shown_suggestions = labels;
            clear_flow_box(suggested_box);
            foreach (var tag in tags) {
                suggested_box.append(build_suggested_tag_button(project_id, card.card_id, tag));
            }
            suggested_heading.set_visible(tags.size > 0);
            suggested_box.set_visible(tags.size > 0);
        } catch (Error e) {
            if (serial == suggestions_serial) {
                clear_suggested_tags();
            }
        }
    }

    private Gtk.Widget build_suggested_tag_button(string project_id, string card_id, SuggestedTag suggestion) {
        var button = new Gtk.Button.with_label(CardSuggestionsPresenter.tag_label(suggestion));
        var description = CardSuggestionsPresenter.tag_description(suggestion);
        button.add_css_class("pill");
        button.set_tooltip_text(description);
        button.update_property(Gtk.AccessibleProperty.LABEL, description, -1);
        button.clicked.connect(() => {
            change_card_tag.begin(project_id, card_id, suggestion.tag, true, button);
        });
        return button;
    }

    private void clear_card_tags() {
        tagged_card_id = null;
        clear_flow_box(card_tags_box);
        // Not "no tags": the next card's aren't known yet.
        card_tags_empty.set_visible(false);
    }

    private void rebuild_card_tags(CardDetail? detail) {
        tagged_card_id = detail != null ? ((!) detail).card_id : null;
        clear_flow_box(card_tags_box);
        var has_tags = detail != null && detail.tags.length > 0;
        card_tags_empty.set_visible(!has_tags);
        if (!has_tags) {
            return;
        }
        foreach (var tag in detail.tags) {
            var chip = build_tag_button(TagsPresenter.card_tag_chip(tag));
            card_tags_box.append(tag in detail.removable_tags
                ? build_removable_tag(detail.project_id, detail.card_id, tag, chip)
                : chip);
        }
    }

    // A tag Holder keeps, with a button to take it off the card. One written in the card's text
    // has none: it goes when the text is edited.
    private Gtk.Widget build_removable_tag(string project_id, string card_id, string tag, Gtk.Widget chip) {
        var remove = new Gtk.Button.from_icon_name("window-close-symbolic");
        remove.add_css_class("flat");
        remove.add_css_class("circular");
        remove.set_valign(Gtk.Align.CENTER);
        remove.set_tooltip_text("Remove tag %s".printf(tag));
        remove.update_property(Gtk.AccessibleProperty.LABEL, "Remove tag %s".printf(tag), -1);
        remove.clicked.connect(() => {
            change_card_tag.begin(project_id, card_id, tag, false, remove);
        });
        var box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        chip.set_hexpand(true);
        box.append(chip);
        box.append(remove);
        return box;
    }

    // Adds or removes a tag Holder keeps. The card's text isn't touched, so neither is the editor.
    private async void change_card_tag(string project_id, string card_id, string tag, bool add,
                                       Gtk.Button button) {
        var tag_api = api as ICardTagApi;
        if (tag_api == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the real API client always has it
        }
        // Only for the card the button was shown for, should that card be left as it's clicked.
        var selected = selected_card();
        if (selected == null || selected.card_id != card_id || selected.project_id != project_id) {
            return;
        }
        button.set_sensitive(false);
        try {
            if (add) {
                yield ((!) tag_api).add_card_tag(project_id, card_id, tag);
            } else {
                yield ((!) tag_api).remove_card_tag(project_id, card_id, tag);
            }
        } catch (Error e) {
            button.set_sensitive(true);
            error_reported(add ? "Could not add the tag" : "Could not remove the tag", e.message);
        }
        // After a failure too: the card may have changed since its tags were read.
        queue_refresh();
    }

    private void rebuild_cloud() {
        clear_flow_box(cloud_box);
        var presentation = TagsPresenter.cloud(all_tags, search_entry.get_text());
        foreach (var chip in presentation.chips) {
            cloud_box.append(build_tag_button(chip));
        }
        cloud_empty.set_text(presentation.empty_text);
        cloud_empty.set_visible(presentation.empty_visible);
    }

    private Gtk.Widget build_tag_button(TagChip chip) {
        var label = new Gtk.Label(chip.label);
        if (chip.css_class.length > 0) {
            label.add_css_class(chip.css_class);
        }
        var button = new Gtk.Button();
        button.set_child(label);
        button.add_css_class("pill");
        button.set_tooltip_text(chip.tooltip);
        var selected_tag = chip.tag;
        button.clicked.connect(() => { show_tag(selected_tag); });
        return button;
    }

    private async void show_tag_results(string tag) {
        var current_api = api;
        var project = selected_project();
        if (current_api == null || project == null) {
            pending_tag = tag; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: show_tag and refresh only call this with an api and a project
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: show_tag and refresh only call this with an api and a project
        }
        var serial = ++results_serial;
        content_stack.set_visible_child_name("results");
        results_title.set_text("Cards tagged #%s".printf(tag));
        clear_list_box(results_list);
        results_empty.set_visible(false);
        try {
            var cards = yield current_api.list_cards_with_tag(project.project_id, tag);
            if (serial != results_serial) {
                // A newer tag (or another project) owns the page now.
                return;
            }
            foreach (var card in cards) {
                var row_button = new Gtk.Button();
                row_button.add_css_class("flat");
                var row = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
                var title = new Gtk.Label(card.title) { xalign = 0.0f };
                title.set_ellipsize(Pango.EllipsizeMode.END);
                row.append(title);
                var updated = new Gtk.Label(TagsPresenter.format_updated_at(card.updated_at)) { xalign = 0.0f };
                updated.add_css_class("caption");
                updated.add_css_class("dim-label");
                row.append(updated);
                row_button.set_child(row);
                var card_id = card.card_id;
                row_button.clicked.connect(() => { card_open_requested(card_id); });
                results_list.append(row_button);
            }
            results_empty.set_visible(cards.size == 0);
        } catch (Error e) {
            if (serial == results_serial) {
                error_reported("Could not load tagged cards", e.message);
            }
        }
    }

    // Back to the tag cloud with the results emptied and any load still in flight dropped. A tag
    // waiting to be shown once a project is selected is kept.
    private void leave_stale_results() {
        results_serial++;
        clear_list_box(results_list);
        results_empty.set_visible(false);
        content_stack.set_visible_child_name("overview");
    }

    private void show_overview() {
        pending_tag = null;
        content_stack.set_visible_child_name("overview");
    }

    private Project? selected_project() {
        return project_selection != null
            ? project_selection.get_selected_item() as Project
            : null;
    }

    // Only asked for once a project is selected, which needs bind_context to have set both.
    private CardSummary? selected_card() {
        return card_selection.get_selected_item() as CardSummary;
    }

    private static void clear_flow_box(Gtk.FlowBox box) {
        Gtk.Widget? child = box.get_first_child();
        while (child != null) {
            var next = child.get_next_sibling();
            box.remove(child);
            child = next;
        }
    }

    private static void clear_list_box(Gtk.ListBox box) {
        Gtk.Widget? child = box.get_first_child();
        while (child != null) {
            var next = child.get_next_sibling();
            box.remove(child);
            child = next;
        }
    }
}

}
