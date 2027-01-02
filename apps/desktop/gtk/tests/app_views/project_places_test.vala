using GLib;

namespace HolderLinuxTests {

private Gtk.Button? places_button(HolderLinux.WorkspacePane workspace, string label) {
    foreach (var widget in av_descendants(workspace.toolbox.places.widget)) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).get_label() == label) return button;
    }
    return null;
}

private Gtk.ToggleButton places_pin(HolderLinux.WorkspacePane workspace, string place) {
    return (Gtk.ToggleButton) av_button_with_tooltip(
        workspace.toolbox.places.widget, "Keep %s open above the card".printf(place)
    );
}

private void test_every_place_can_be_found() {
    foreach (var place in HolderLinux.ProjectPlace.all()) {
        assert(((!) HolderLinux.ProjectPlace.find(place.id)).title == place.title);
    }
    assert(HolderLinux.ProjectPlace.find("debug") == null);
    assert(HolderLinux.ProjectPlace.find(null) == null);
}

private void test_only_a_choice_ends_a_visit() {
    var visit = new HolderLinux.PlaceVisit();
    visit.begin("p1", "c1");
    // The same card loaded again, and the card behind the place going to Trash.
    assert(!visit.ends_with("p1", "c1"));
    assert(!visit.ends_with("p1", null));
    assert(visit.ends_with("p1", "c1"));

    visit.begin("p1", "c1");
    assert(visit.ends_with("p1", "c2"));
    assert(visit.ends_with("p2", null));
    visit.choose_card();
    assert(visit.ends_with("p1", "c1"));
    visit.begin("p1", "c1");
    assert(!visit.ends_with("p1", "c1"));
}

private void test_a_place_takes_the_cards_place() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    int changes = 0;
    w.place_changed.connect(() => { changes++; });
    f.present();
    w.show_find_replace_bar(true);
    w.set_card_open(true);

    foreach (var place in HolderLinux.ProjectPlace.all()) {
        w.show_place(place.id);
        assert(w.open_place == place.id && w.toolbox.places.shown == place.id);
        assert(w.toolbox.places.widget.get_visible() && !w.content_stack.get_visible());
    }
    assert(changes == HolderLinux.ProjectPlace.all().length);
    // What is only about a card is away meanwhile.
    assert(!f.find_bar().get_reveal_child());
    assert(!w.card_bar.menu_btn.get_mapped());
    assert(!f.toggle("Toggle card editor").get_visible());

    // Find is about the card's text, so it goes back to it.
    w.show_find_replace_bar(false);
    assert(w.open_place == null && w.toolbox.places.shown == null);
    assert(w.content_stack.get_visible_child_name() == "editor");
    assert(w.card_bar.menu_btn.get_mapped());

    // So do searching, and a tag.
    w.show_place("trash");
    w.show_search_mode();
    assert(w.open_place == null);
    w.show_place("trash");
    w.show_tag("boiler");
    assert(w.open_place == null && w.is_card_details_visible());

    // A place is shown even with the editor turned off.
    f.toggle("Toggle card editor").set_active(false);
    w.show_place("flowboard");
    assert(w.toolbox.places.widget.get_visible());
    w.toolbox.show_place("debug");
    assert(w.toolbox.places.shown == "flowboard");
    f.destroy();
}

private void test_a_place_has_its_own_help() {
    var f = new RecordingWorkspace();
    string? asked = null;
    f.workspace.toolbox.place_help_requested.connect((place_id) => { asked = place_id; });
    f.workspace.show_place("milestones");
    av_button_with_tooltip(f.workspace.toolbox.places.widget, "Help").clicked();
    assert(asked == "milestones");
    f.destroy();
}

private void test_the_flowboard_says_which_card_it_is_inside() {
    var f = new RecordingWorkspace();
    var projects = new GLib.ListStore(typeof(HolderLinux.Project));
    projects.append(new HolderLinux.Project("p1", "Research", "encrypted_git", "/tmp/p1", 10, 10));
    var cards = new GLib.ListStore(typeof(HolderLinux.CardSummary));
    cards.append(new HolderLinux.CardSummary("c1", "p1", "Reading list", "c1.md", 1024.0, null, 20, 20));
    cards.append(new HolderLinux.CardSummary("c2", "p1", "Maps", "c2.md", 1024.0, "c1", 20, 20));
    var project_selection = new Gtk.SingleSelection(projects);
    var card_selection = new Gtk.SingleSelection(cards);
    card_selection.set_selected(1);
    var toolbox = f.workspace.toolbox;
    toolbox.bind_connections_context(project_selection, cards, card_selection);
    var board = new HolderLinux.FlowboardController(project_selection, cards);
    board.context_load_requested.connect((project_id, parent) => {
        var path = new Gee.ArrayList<HolderLinux.CardContextBreadcrumb>();
        path.add(new HolderLinux.CardContextBreadcrumb("project", "Research", project_id, null));
        if (parent == "c1") {
            path.add(new HolderLinux.CardContextBreadcrumb("card", "Reading list", null, "c1"));
        }
        board.apply_card_context(project_id, parent, new HolderLinux.CardContextData(
            new HolderLinux.CardContextProject(project_id, "Research"), parent, path,
            new Gee.ArrayList<HolderLinux.CardContextCard>()
        ));
    });
    toolbox.bind_flowboard_controller(board);
    string? opened = null;
    toolbox.flowboard_card_open_requested.connect((card_id) => { opened = card_id; });
    f.present();

    // It starts at the open card, and asked for again it goes to the top.
    f.workspace.show_place("flowboard");
    assert(board.level_card_id() == "c1");
    var open_card = (!) places_button(f.workspace, "Open Card");
    assert(open_card.get_mapped());
    open_card.clicked();
    assert(opened == "c1");
    f.workspace.show_place("flowboard");
    assert(board.level_card_id() == null && !open_card.get_mapped());

    // The path leads up as well.
    board.show_level_with("c2");
    assert(board.level_card_id() == "c1");
    ((!) places_button(f.workspace, "Research")).clicked();
    assert(board.level_card_id() == null);

    // The graph is the whole project's from the left, and the card's from Card Details.
    f.workspace.show_place("connections");
    assert(toolbox.connections_tool.get_trail().length == 0);
    assert(places_button(f.workspace, "Research") == null);
    toolbox.connections_tool.graph_requested();
    assert(string.joinv(" > ", toolbox.connections_tool.get_trail()) == "Research > Maps");
    ((!) places_button(f.workspace, "Research")).clicked();
    assert(toolbox.connections_tool.get_trail().length == 0);
    f.destroy();
}

private void test_a_pinned_place_stays_above_the_card() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    var place = w.toolbox.places.widget;
    int changes = 0;
    w.place_changed.connect(() => { changes++; });
    f.present();
    av_settle();
    w.set_card_open(true);
    w.show_place("flowboard");
    assert(!w.card_in_view);
    var pin = places_pin(w, "Flowboard");
    assert(wait_for_condition(() => pin.get_visible()));

    pin.set_active(true);
    assert(w.place_pinned && w.card_in_view && changes == 2);
    assert(place.get_visible() && w.content_stack.get_visible());
    // The buttons for the card are with the card, so under the place.
    assert(w.card_bar.menu_btn.get_mapped() && w.card_bar.buttons[0].get_mapped());
    assert(wait_for_condition(() => {
        Graphene.Rect bar = {};
        Graphene.Rect above = {};
        return w.card_bar.compute_bounds(w.widget, out bar) && place.compute_bounds(w.widget, out above) &&
               above.get_height() > 0 && bar.get_y() >= above.get_y() + above.get_height();
    }));
    f.toggle("Card Details: links, tags and history").set_active(true);
    assert(w.toolbox.card_details.widget.get_visible());

    // Another card, a search or a tag shows under the place, which stays.
    w.show_editor_mode();
    w.show_search_mode();
    assert(w.content_stack.get_visible_child_name() == "search");
    w.show_tag("boiler");
    w.show_find_replace_bar(false);
    assert(w.open_place == "flowboard" && w.content_stack.get_visible_child_name() == "editor");

    // A dragged divider is remembered as a part of the height.
    var split = (Gtk.Paned) (!) place.get_parent();
    assert(wait_for_condition(() => split.get_height() > 0 && split.get_position() > 0));
    split.set_position((int) (split.get_height() * 0.6));
    assert(w.place_share > 0.55 && w.place_share < 0.65);

    // Turned off, there is just the card.
    pin.set_active(false);
    assert(!w.place_pinned && w.open_place == null && !w.card_in_view);
    assert(!place.get_visible() && w.content_stack.get_visible());

    w.place_pinned = true;
    w.show_place("history");
    assert(w.card_in_view);
    w.leave_place();
    assert(w.open_place == null && w.place_pinned);
    f.destroy();
}

private void test_a_low_window_shows_the_place_alone() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    w.place_pinned = true;
    f.window.set_default_size(1000, 420);
    f.window.present();
    av_settle();
    w.show_place("flowboard");
    av_settle();
    assert(!w.card_in_view && !w.content_stack.get_visible());
    assert(w.place_pinned && !places_pin(w, "Flowboard").get_visible());

    // Windows keeps the size of a window that is showing, unless its content needs more.
    ((!) f.window.get_child()).set_size_request(-1, 860);
    f.window.set_default_size(1000, 900);
    assert(wait_for_condition(() => w.card_in_view && w.content_stack.get_visible()));
    assert(places_pin(w, "Flowboard").get_visible());
    f.destroy();
}

private void test_the_terminal_leaves_the_card_being_written() {
    var f = new RecordingWorkspace();
    var w = f.workspace;
    f.window.set_default_size(1000, 700);
    f.window.present();
    w.place_pinned = true;
    w.show_place("history");
    assert(wait_for_condition(() => w.card_in_view));
    w.set_terminal_visible(true);
    assert(wait_for_condition(() => w.open_place == null));
    assert(w.content_stack.get_visible() && !w.toolbox.places.widget.get_visible());

    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.card_in_view));
    assert(w.open_place == "history" && w.content_stack.get_visible());

    // Nor what is open instead of the text, or the find bar.
    w.show_find_replace_bar(false);
    w.content_stack.set_visible_child_name("search");
    w.set_terminal_visible(true);
    assert(wait_for_condition(() => w.open_place == null));
    assert(w.content_stack.get_visible_child_name() == "search");
    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.card_in_view));
    assert(w.content_stack.get_visible_child_name() == "search");
    assert(w.find_revealer.get_reveal_child());
    w.show_editor_mode();

    // Chosen while there's no room, the place is what they want to see.
    w.set_terminal_visible(true);
    assert(wait_for_condition(() => w.open_place == null));
    w.show_place("history");
    av_settle();
    assert(w.open_place == "history" && !w.card_in_view);

    // Connections is still about the whole project afterwards.
    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.card_in_view));
    w.show_place("connections");
    w.set_terminal_visible(true);
    assert(wait_for_condition(() => w.open_place == null));
    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.open_place == "connections"));
    assert(w.toolbox.connections_tool.whole_project);

    // Searching or opening a card meanwhile doesn't lose it.
    w.set_terminal_visible(true);
    w.show_editor_mode();
    assert(wait_for_condition(() => w.open_place == null));
    w.show_search_mode();
    w.show_editor_mode();
    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.open_place == "connections" && w.card_in_view));

    w.set_card_details_visible(true);
    w.show_version_mode();
    w.set_terminal_visible(true);
    assert(wait_for_condition(() => w.open_place == null));
    w.set_terminal_visible(false);
    assert(wait_for_condition(() => w.card_in_view));
    assert(w.is_showing_version());

    // Left by hand, it doesn't come back.
    w.leave_place();
    w.set_terminal_visible(false);
    av_settle();
    assert(w.open_place == null);
    f.destroy();
}

private void test_an_old_version_fits_under_a_pinned_place_with_large_text() {
    var gtk = Gtk.Settings.get_default();
    var usual = gtk.gtk_font_name;
    gtk.gtk_font_name = "Sans 18";
    var f = new RecordingWorkspace();
    var w = f.workspace;
    f.window.set_default_size(1000, 600);
    f.window.present();
    w.place_pinned = true;
    w.show_place("history");
    assert(wait_for_condition(() => w.card_in_view));
    w.show_version_mode();
    av_settle();
    assert(w.open_place == "history" && w.card_in_view && w.is_showing_version());
    int least;
    w.content_stack.get_visible_child().measure(Gtk.Orientation.VERTICAL, -1, out least, null, null, null);
    assert(least <= 220);
    f.destroy();
    gtk.gtk_font_name = usual;
}

private void test_the_window_keeps_both_in_view() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.settings.set_boolean(HolderLinux.AppSettings.KEY_PLACE_PINNED, true);
    f.settings.set_double(HolderLinux.AppSettings.KEY_PLACE_SHARE, 0.4);
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    assert(workspace.place_pinned && workspace.place_share == 0.4);
    workspace.show_place("history");
    assert(wait_for_condition(() => workspace.card_in_view));
    assert(f.window.get_title() == "Card 1");

    f.open_card("c2");
    f.window.show_loaded_card();
    assert(workspace.open_place == "history" && workspace.card_in_view);
    assert(((!) f.controller().get_current_card()).card_id == "c2" && f.window.get_title() != "Project 1");

    // Turning it off is remembered at once.
    places_pin(workspace, "History").set_active(false);
    assert(workspace.open_place == null);
    assert(!f.settings.get_boolean(HolderLinux.AppSettings.KEY_PLACE_PINNED));
    f.destroy();
}

private void test_an_assignment_opens_its_projects_history() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;
    workspace.ai_panel.assignments.inspect_requested("p-other", "example");
    assert(workspace.open_place == null);
    workspace.ai_panel.assignments.inspect_requested("p1", "example");
    assert(workspace.open_place == "history");
    assert(f.controller().selected_card_id() == "c1");
    f.destroy();
}

private void test_a_place_stays_until_something_is_chosen() {
    var f = new WindowFixture();
    f.open_loaded();
    f.open_card("c1");
    var workspace = f.window.workspace_for_tests;

    // The card being loaded again, as after a sync, isn't a choice.
    workspace.show_place("history");
    f.window.show_loaded_card();
    assert(workspace.open_place == "history");

    // Nor is a click on another project's name, before that project is there.
    f.window.back_to_project("p-other");
    assert(workspace.open_place == "history");
    f.window.back_to_project("p1");
    assert(workspace.open_place == null);
    workspace.show_place("history");

    // Clicking the card that is open behind it is.
    workspace.toolbox.history_card_open_requested("c1");
    assert(wait_for_condition(() => workspace.open_place == null));
    assert(workspace.content_stack.get_visible_child_name() == "editor");
    f.destroy();
}

// A card that didn't load can come back over a help page, once a sync has repaired it.
private void test_a_repaired_card_is_not_loaded_over_new_words() {
    var f = new WindowFixture();
    f.api.include_card2 = true;
    f.open_loaded();
    f.open_card("c1");
    f.api.fail_get_card = true;
    f.window.request_card_selection("c2");
    assert(wait_for_condition(() => f.controller().selected_card_id() == "c2"
        && f.controller().get_current_card() == null));
    av_settle();
    var workspace = f.window.workspace_for_tests;

    // Its row leads back from a place, though there is nothing to open.
    workspace.show_place("history");
    f.window.back_to_card("c2");
    assert(workspace.open_place == null);

    f.window.show_tool_help_page("connections");
    assert(wait_for_condition(() => f.editor_text().contains("Connect your ideas")));
    f.api.fail_get_card = false;
    f.controller().retry_failed_card.begin();
    assert(wait_for_condition(() => f.controller().get_current_card() != null));
    f.window.append_text_to_current_card("My own words");
    var loads = f.api.get_card_calls;
    f.window.back_to_card("c2");
    f.window.back_to_project("p1");
    av_settle();
    assert(f.api.get_card_calls == loads);
    assert(f.editor_text().contains("My own words"));
    f.destroy();
}

internal void register_project_places_tests() {
    av_add_test("/app_views/project_places/repaired_card", test_a_repaired_card_is_not_loaded_over_new_words);
    av_add_test("/app_views/project_places/all", test_every_place_can_be_found);
    av_add_test("/app_views/project_places/visit", test_only_a_choice_ends_a_visit);
    av_add_test("/app_views/project_places/instead_of_the_card", test_a_place_takes_the_cards_place);
    av_add_test("/app_views/project_places/help", test_a_place_has_its_own_help);
    av_add_test("/app_views/project_places/paths", test_the_flowboard_says_which_card_it_is_inside);
    av_add_test("/app_views/project_places/toolbox_opened", test_the_terminal_leaves_the_card_being_written);
    av_add_test("/app_views/project_places/pinned", test_a_pinned_place_stays_above_the_card);
    av_add_test("/app_views/project_places/low_window", test_a_low_window_shows_the_place_alone);
    av_add_test("/app_views/project_places/version_large_text", test_an_old_version_fits_under_a_pinned_place_with_large_text);
    av_add_test("/app_views/project_places/window_pinned", test_the_window_keeps_both_in_view);
    av_add_test("/app_views/project_places/inspect_assignment", test_an_assignment_opens_its_projects_history);
    av_add_test("/app_views/project_places/stays", test_a_place_stays_until_something_is_chosen);
}

}
