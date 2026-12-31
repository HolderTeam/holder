using GLib;

namespace HolderLinuxTests {

// c1 (open) mentions c2, whose title another card shares, in its body; and c3 in its title.
private ConnectionsViewHarness cvm_harness(SuggestionFakeApi api) {
    var two = new HolderLinux.SuggestedLink(cv_card("c2", "p1", "Card Two"), true);
    two.title = {};
    two.body = {{10, 14}};
    var three = new HolderLinux.SuggestedLink(cv_card("c3", "p1", "Card Three"), false);
    three.title = {{0, 4}};
    three.body = {};
    api.suggestions.links.add(two);
    api.suggestions.links.add(three);
    var path = new Gee.ArrayList<string>();
    path.add("Notes");
    path.add("Card Two");
    api.paths["c2"] = path;

    var h = new ConnectionsViewHarness();
    h.api = api;
    h.project_store.append(cv_project("p1", "Project One", 3));
    h.projects.set_selected(0);
    h.card_store.append(cv_card("c1", "p1", "Card One", 10));
    h.card_store.append(cv_card("c2", "p1", "Card Two", 20));
    h.card_store.append(cv_card("c3", "p1", "Card Three", 30));
    h.cards.set_selected(0);
    h.start();
    return h;
}

private Gtk.ListBox cvm_list(ConnectionsViewHarness h) {
    foreach (var widget in cv_descendants(h.view.links_widget)) {
        var list = widget as Gtk.ListBox;
        if (list != null) {
            return (!) list;
        }
    }
    assert_not_reached();
}

private bool cvm_shown(ConnectionsViewHarness h) {
    var list = cvm_list(h);
    return ((!) list.get_parent()).get_visible() && list.get_first_child() != null;
}

private int cvm_rows(ConnectionsViewHarness h) {
    int rows = 0;
    for (var child = cvm_list(h).get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        rows++;
    }
    return rows;
}

// The texts of row [index]'s labels and buttons, in tree order.
private Gee.ArrayList<string> cvm_row_texts(ConnectionsViewHarness h, int index) {
    var row = cvm_list(h).get_row_at_index(index);
    assert(row != null);
    var texts = new Gee.ArrayList<string>();
    foreach (var widget in cv_descendants((!) row)) {
        var label = widget as Gtk.Label;
        if (label != null) {
            texts.add(((!) label).get_text());
        }
    }
    return texts;
}

private Gtk.Button cvm_button(ConnectionsViewHarness h, int index, string text) {
    foreach (var widget in cv_descendants((!) cvm_list(h).get_row_at_index(index))) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).get_label() == text) {
            return (!) button;
        }
    }
    assert_not_reached();
}

private void test_mentions_show_where_cards_are_mentioned() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    assert(cvm_rows(h) == 2);
    var two = cvm_row_texts(h, 0);
    assert(two.size == 4);
    assert(two[0] == "Card Two");
    // Where it sits and how it starts: another card shares its title.
    assert(two[1] == "Notes · Body");
    assert(two[2] == "Body");
    assert(two[3] == "Link");
    var three = cvm_row_texts(h, 1);
    assert(three.size == 3);
    assert(three[1] == "Card 1");
    assert(api.last_language == "en");

    cvm_list(h).row_activated((!) cvm_list(h).get_row_at_index(1));
    assert(h.card_opens.size == 1 && h.card_opens[0] == "c3");
}

private void test_link_links_and_takes_the_row_away() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    cvm_button(h, 0, "Link").clicked();
    assert(h.wait(() => api.linked.size == 1 && cvm_rows(h) == 1));
    assert(api.linked[0] == "c1>c2");
    assert(h.toasts.contains("Linked to Card Two."));
    assert(cvm_row_texts(h, 0)[0] == "Card Three");

    cvm_button(h, 0, "Link").clicked();
    assert(h.wait(() => api.linked.size == 2 && !cvm_shown(h)));
}

private void test_a_failed_link_keeps_the_row() {
    var api = new SuggestionFakeApi();
    api.fail_link = true;
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    var link = cvm_button(h, 0, "Link");
    link.clicked();
    assert(h.wait(() => h.errors.size == 1));
    assert(h.errors[0] == "Failed to link card|link failed");
    assert(link.get_sensitive());
    assert(cvm_rows(h) == 2);
}

private void test_mentions_stay_put_when_a_save_refills_the_list() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    h.cards.set_autoselect(false);
    assert(h.wait(() => cvm_shown(h)));
    var row = cvm_list(h).get_row_at_index(0);
    var calls = api.suggest_calls;

    // As StoreSyncController does after each save.
    h.card_store.remove_all();
    assert(h.cards.get_selected_item() == null);
    assert(cvm_rows(h) == 2);
    h.card_store.append(cv_card("c1", "p1", "Card One", 10));
    h.card_store.append(cv_card("c2", "p1", "Card Two", 20));
    h.card_store.append(cv_card("c3", "p1", "Card Three", 30));
    h.cards.set_selected(0);
    assert(h.wait(() => api.suggest_calls > calls));
    h.wait(() => false, 200);
    assert(cvm_list(h).get_row_at_index(0) == row);
    assert(cvm_rows(h) == 2);
}

private void test_a_card_linked_in_the_text_is_left_out() {
    var api = new SuggestionFakeApi();
    api.reflect_update_in_get_card = true;
    api.update_card_calls = 1;
    api.last_updated_title = "Card 1";
    api.last_updated_content = "# Card 1\n\nSee [[card three]].";
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    assert(cvm_rows(h) == 1);
    assert(cvm_row_texts(h, 0)[0] == "Card Two");
}

private void test_a_text_link_to_a_shared_title_hides_nothing() {
    var api = new SuggestionFakeApi();
    // Card Two shares its title with another card; Card Three does not.
    api.reflect_update_in_get_card = true;
    api.update_card_calls = 1;
    api.last_updated_title = "Card 1";
    api.last_updated_content = "# Card 1\n\n[[Card Two]] [[Card Three]]";
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    assert(cvm_rows(h) == 1);
    assert(cvm_row_texts(h, 0)[0] == "Card Two");
}

private void test_cards_linked_in_the_text_leave_room_for_others() {
    var api = new SuggestionFakeApi();
    var text = new StringBuilder("# Card 1\n\n");
    for (int i = 0; i < 12; i++) {
        text.append("[[Linked %d]] ".printf(i));
        api.suggestions.links.add(new HolderLinux.SuggestedLink(cv_card("l%d".printf(i), "p1", "Linked %d".printf(i)), false));
    }
    for (int i = 0; i < 12; i++) {
        api.suggestions.links.add(new HolderLinux.SuggestedLink(cv_card("o%d".printf(i), "p1", "Other %d".printf(i)), false));
    }
    api.reflect_update_in_get_card = true;
    api.update_card_calls = 1;
    api.last_updated_title = "Card 1";
    api.last_updated_content = text.str;
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    assert(cvm_rows(h) == 10);
    assert(cvm_row_texts(h, 0)[0] == "Other 0");
}

private void test_mentions_leave_with_their_card() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    // Another card mentions nothing: the first card's rows go at once.
    api.suggestions.links.clear();
    h.cards.set_selected(1);
    assert(h.wait(() => !cvm_shown(h) && cvm_rows(h) == 0));

    // No card selected: the project's board, and no mentions.
    api.fail_suggestions = true;
    h.cards.set_selected(0);
    assert(h.wait(() => h.logs.any_match((line) => line == "Mentioned here failed: suggestions failed")));
    h.cards.set_selected(Gtk.INVALID_LIST_POSITION);
    assert(h.cards.get_selected() == Gtk.INVALID_LIST_POSITION);
    assert(h.wait(() => !cvm_shown(h)));
}

private void test_a_link_kept_from_the_last_card_links_nothing() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    var link = cvm_button(h, 1, "Link");

    h.cards.set_selected(1);
    // Gone before the new card's rows arrive, and a Link kept from before links nothing.
    assert(cvm_rows(h) == 0);
    link.clicked();
    assert(!h.wait(() => api.linked.size > 0, 300));
}

private void test_mentions_need_the_suggestion_api() {
    var h = new ConnectionsViewHarness();
    h.project_store.append(cv_project("p1", "Project One", 2));
    h.projects.set_selected(0);
    h.card_store.append(cv_card("c1", "p1", "Card One", 10));
    h.card_store.append(cv_card("c2", "p1", "Card Two", 20));
    h.cards.set_selected(0);
    h.start();
    assert(h.wait_for_structure("Project: "));
    assert(!cvm_shown(h));
}


private void test_exact_duplicates_are_marked() {
    var api = new SuggestionFakeApi();
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    // Card Three now shares Card Two's title too, with the same place and text.
    var three = new HolderLinux.SuggestedLink(cv_card("c3", "p1", "Card Two"), true);
    three.title = {};
    three.body = {{10, 14}};
    api.suggestions.links.remove_at(1);
    api.suggestions.links.add(three);
    api.paths["c3"] = api.paths["c2"];
    h.cards.set_selected(1);
    h.cards.set_selected(0);
    assert(h.wait(() => cvm_rows(h) == 2 && cvm_row_texts(h, 1)[1] == "Notes · Body (duplicate)"));
    assert(cvm_row_texts(h, 0)[1] == "Notes · Body (duplicate)");
    assert(cvm_row_texts(h, 1)[1] == "Notes · Body (duplicate)");
}

private void test_a_card_gone_since_matching_is_left_out_alone() {
    var api = new SuggestionFakeApi();
    api.missing.add("c2");
    var h = cvm_harness(api);
    assert(h.wait(() => cvm_shown(h)));
    assert(cvm_rows(h) == 1);
    assert(cvm_row_texts(h, 0)[0] == "Card Three");
    assert(h.logs.any_match((line) => line == "Mentioned here left out a card: card not found"));
}

public void register_connections_view_mentions_tests() {
    Test.add_func("/holder/connections-tool-view/mentions/duplicates", test_exact_duplicates_are_marked);
    Test.add_func("/holder/connections-tool-view/mentions/stale-link", test_a_link_kept_from_the_last_card_links_nothing);
    Test.add_func("/holder/connections-tool-view/mentions/gone", test_a_card_gone_since_matching_is_left_out_alone);
    Test.add_func("/holder/connections-tool-view/mentions/shown", test_mentions_show_where_cards_are_mentioned);
    Test.add_func("/holder/connections-tool-view/mentions/link", test_link_links_and_takes_the_row_away);
    Test.add_func("/holder/connections-tool-view/mentions/link-fails", test_a_failed_link_keeps_the_row);
    Test.add_func("/holder/connections-tool-view/mentions/save", test_mentions_stay_put_when_a_save_refills_the_list);
    Test.add_func("/holder/connections-tool-view/mentions/text-link", test_a_card_linked_in_the_text_is_left_out);
    Test.add_func("/holder/connections-tool-view/mentions/text-link-shared", test_a_text_link_to_a_shared_title_hides_nothing);
    Test.add_func("/holder/connections-tool-view/mentions/text-links-many", test_cards_linked_in_the_text_leave_room_for_others);
    Test.add_func("/holder/connections-tool-view/mentions/card-change", test_mentions_leave_with_their_card);
    Test.add_func("/holder/connections-tool-view/mentions/no-api", test_mentions_need_the_suggestion_api);
}

}
