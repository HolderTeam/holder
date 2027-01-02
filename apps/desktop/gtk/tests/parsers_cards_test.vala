using GLib;

namespace HolderLinuxTests {

private Json.Object parse_json_object(string payload) {
    var parser = new Json.Parser();
    try {
        parser.load_from_data(payload, -1);
    } catch (Error e) {
        assert_not_reached();
    }
    return parser.get_root().get_object();
}

private void test_parse_cards_full_and_defaults() {
    var root = parse_json_object(
        "{\"data\":{\"items\":[" +
        "{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"One\",\"rel_path\":\"a.md\",\"sort_key\":1.5,\"parent_card_id\":\"p\",\"created_at\":10,\"updated_at\":11}," +
        "{\"card_id\":\"c2\",\"project_id\":\"p1\",\"title\":\"Two\",\"parent_card_id\":null}," +
        "{\"card_id\":\"c3\",\"project_id\":\"p2\",\"title\":\"Three\"}" +
        "],\"next_cursor\":null}}"
    );

    Gee.ArrayList<HolderLinux.CardSummary> cards;
    try {
        cards = HolderLinux.ApiParsersCards.parse_cards(root);
    } catch (Error e) {
        assert_not_reached();
    }

    assert(cards.size == 3);
    assert(cards[0].card_id == "c1");
    assert(cards[0].project_id == "p1");
    assert(cards[0].title == "One");
    assert(cards[0].rel_path == "a.md");
    assert(cards[0].sort_key == 1.5);
    assert(cards[0].parent_card_id == "p");
    assert(cards[0].created_at == 10);
    assert(cards[0].updated_at == 11);

    assert(cards[1].parent_card_id == null);
    assert(cards[1].rel_path == "");
    assert(cards[1].sort_key == 0.0);
    assert(cards[1].created_at == 0);
    assert(cards[1].updated_at == 0);

    assert(cards[2].parent_card_id == null);
    assert(cards[2].rel_path == "");
    assert(cards[2].sort_key == 0.0);
}

private void test_parse_link_kinds_preserves_order_and_direction_labels() {
    var root = parse_json_object("""
{"ok":true,"data":[
  {"kind":"depends_on","forward_label":"Depends on","reverse_label":"Required by"},
  {"kind":"child_of","forward_label":"Parent","reverse_label":"Child"}
]}
""");
    try {
        var kinds = HolderLinux.ApiParsersCards.parse_link_kinds(root);
        assert(kinds.size == 2);
        assert(kinds[0].kind == "depends_on");
        assert(kinds[0].forward_label == "Depends on");
        assert(kinds[0].reverse_label == "Required by");
        assert(kinds[1].kind == "child_of");
        assert(kinds[1].forward_label == "Parent");
        assert(kinds[1].reverse_label == "Child");
    } catch (Error e) {
        assert_not_reached();
    }
}

private void test_parse_link_kinds_accepts_an_empty_catalog() {
    try {
        var kinds = HolderLinux.ApiParsersCards.parse_link_kinds(
            parse_json_object("{\"ok\":true,\"data\":[]}"));
        assert(kinds.size == 0);
    } catch (Error e) {
        assert_not_reached();
    }
}

private void test_parse_link_kinds_missing_data_is_protocol_error() {
    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_link_kinds(parse_json_object("{\"ok\":true}"));
    } catch (HolderLinux.ApiError.PROTOCOL e) {
        assert(e.message == "Missing data for link kinds response");
        got_protocol = true;
    } catch (Error e) {
        assert_not_reached();
    }
    assert(got_protocol);
}

private void test_parse_cards_missing_data_is_protocol_error() {
    var root = parse_json_object("{\"ok\":true}");
    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_cards(root);
    } catch (Error e) {
        got_protocol = e.message.contains("Missing data for cards response");
    }
    assert(got_protocol);
}

private void test_parse_card_detail_full_and_default() {
    var root_full = parse_json_object(
        "{\"data\":{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"T\",\"content\":\"#android Body\",\"updated_at\":99,\"tags\":[\"android\",\"sync\"],\"tag_occurrences\":[{\"tag\":\"android\",\"byte_start\":0,\"byte_end\":8}]}}"
    );

    HolderLinux.CardDetail full;
    try {
        full = HolderLinux.ApiParsersCards.parse_card_detail(root_full);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(full.card_id == "c1");
    assert(full.project_id == "p1");
    assert(full.title == "T");
    assert(full.content == "#android Body");
    assert(full.updated_at == 99);
    assert(full.tags.length == 2);
    assert(full.tags[0] == "android");
    assert(full.tag_occurrences.length == 1);
    assert(full.tag_occurrences[0].byte_end == 8);

    var root_default = parse_json_object(
        "{\"data\":{\"card_id\":\"c2\",\"project_id\":\"p2\",\"title\":\"X\",\"content\":\"Y\"}}"
    );
    HolderLinux.CardDetail defaults;
    try {
        defaults = HolderLinux.ApiParsersCards.parse_card_detail(root_default);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(defaults.updated_at == 0);
    assert(defaults.tags.length == 0);
    assert(defaults.tag_occurrences.length == 0);
}

private void test_parse_project_tags() {
    var root = parse_json_object(
        "{\"data\":[{\"tag\":\"sync\",\"card_count\":4},{\"tag\":\"android\",\"card_count\":2}]}"
    );
    Gee.ArrayList<HolderLinux.TagCount> tags;
    try {
        tags = HolderLinux.ApiParsersCards.parse_project_tags(root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(tags.size == 2);
    assert(tags[0].tag == "sync");
    assert(tags[0].card_count == 4);

    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_project_tags(parse_json_object("{\"ok\":true}"));
    } catch (Error e) {
        got_protocol = e.message.contains("Missing data for project tags response");
    }
    assert(got_protocol);
}

private void test_parse_card_detail_missing_data_is_protocol_error() {
    var root = parse_json_object("{\"ok\":true}");
    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_card_detail(root);
    } catch (Error e) {
        got_protocol = e.message.contains("Missing data for card response");
    }
    assert(got_protocol);
}

private void test_parse_card_links_and_link_defaults() {
    var root = parse_json_object(
        "{\"data\":[" +
        "{\"source_project_id\":\"p1\",\"source_id\":\"a\",\"target_project_id\":\"p2\",\"target_id\":\"b\"," +
        "\"target_type\":\"card\",\"kind\":\"ref\",\"label\":\"L\",\"created_at\":9}," +
        "{\"source_id\":\"x\",\"target_id\":\"y\",\"label\":null}" +
        "]}"
    );

    Gee.ArrayList<HolderLinux.CardLink> links;
    try {
        links = HolderLinux.ApiParsersCards.parse_card_links(root);
    } catch (Error e) {
        assert_not_reached();
    }

    assert(links.size == 2);
    assert(links[0].from_card_id == "a");
    assert(links[0].to_card_id == "b");
    assert(links[0].to_type == "card");
    assert(links[0].kind == "ref");
    assert(links[0].label == "L");
    assert(links[0].created_at == 9);
    assert(links[0].source_project_id == "p1");
    assert(links[0].target_project_id == "p2");

    assert(links[1].from_card_id == "x");
    assert(links[1].to_card_id == "y");
    assert(links[1].to_type == "card");
    assert(links[1].kind == "ref");
    assert(links[1].label == null);
    assert(links[1].created_at == 0);
}

private void test_parse_card_links_missing_data_is_protocol_error() {
    var root = parse_json_object("{\"ok\":true}");
    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_card_links(root);
    } catch (Error e) {
        got_protocol = e.message.contains("Missing data for card links response");
    }
    assert(got_protocol);
}

private void test_parse_card_move_result_full_and_defaults() {
    var full = parse_json_object(
        "{\"card_id\":\"c1\",\"parent_card_id\":\"p\",\"sort_key\":2.0,\"title\":\"Inbox\"}"
    );

    HolderLinux.CardMoveResult moved;
    try {
        moved = HolderLinux.ApiParsersCards.parse_card_move_result(full);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(moved.card_id == "c1");
    assert(moved.parent_card_id == "p");
    assert(moved.sort_key == 2.0);

    var defaults = parse_json_object(
        "{\"card_id\":\"c2\",\"parent_card_id\":null,\"sort_key\":1.0}"
    );
    HolderLinux.CardMoveResult moved_default;
    try {
        moved_default = HolderLinux.ApiParsersCards.parse_card_move_result(defaults);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(moved_default.parent_card_id == null);
}

private void test_parse_card_move_result_missing_fields_is_protocol_error() {
    var bad = parse_json_object("{\"card_id\":\"c1\"}");
    bool got_protocol = false;
    try {
        HolderLinux.ApiParsersCards.parse_card_move_result(bad);
    } catch (Error e) {
        got_protocol = e.message.contains("Missing fields for card move result");
    }
    assert(got_protocol);
}

private void test_parse_project_calendar_and_milestones() {
    // 200 and 220 are 1970-01-01T00:03:20Z and 00:03:40Z; m2 starts outside the window.
    var root = parse_json_object(
        "{\"data\":{" +
        "\"milestones\":[{\"milestone_id\":\"m1\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"datetime\":\"1970-01-01T01:03:20+01:00\"}," +
        "{\"role\":\"due\",\"date\":\"1970-01-02\"}," +
        "{\"role\":\"end\",\"datetime\":\"1970-01-01T00:03:40Z\"}]," +
        "\"kind\":\"Exam\",\"description\":\"Final\",\"created_at\":10,\"updated_at\":11," +
        "\"card_title\":\"Revision\"}," +
        "{\"milestone_id\":\"m2\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"datetime\":\"1970-01-01T00:16:40Z\"}]," +
        "\"kind\":null,\"description\":null,\"created_at\":10,\"updated_at\":11," +
        "\"card_title\":\"Revision\"}]," +
        "\"created_cards\":[{\"card_id\":\"c2\",\"title\":\"Created\",\"created_at\":150,\"updated_at\":150}]," +
        "\"updated_cards\":[{\"card_id\":\"c3\",\"title\":\"Updated\",\"created_at\":120,\"updated_at\":250}]}}"
    );
    HolderLinux.ProjectCalendar parsed;
    try {
        parsed = HolderLinux.ApiParsersCards.parse_project_calendar(root, "p1", 100, 500);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(parsed.project_id == "p1");
    assert(parsed.from_epoch == 100);
    assert(parsed.to_epoch == 500);
    assert(parsed.milestones.length == 1);
    assert(parsed.milestones[0].milestone_id == "m1");
    assert(parsed.milestones[0].project_id == "p1");
    assert(parsed.milestones[0].start_at == 200);
    assert(parsed.milestones[0].end_at == 220);
    assert(!parsed.milestones[0].all_day);
    assert(parsed.milestones[0].dates_json.contains("\"due\""));
    assert(parsed.milestones[0].kind == "Exam");
    assert(parsed.milestones[0].card_title == "Revision");
    assert(parsed.created_cards.length == 1);
    assert(parsed.created_cards[0].card_id == "c2");
    assert(parsed.updated_cards.length == 1);
    assert(parsed.updated_cards[0].updated_at == 250);

    // A day starts at its local midnight. A milestone with no single start is shown by its
    // earliest date whose role it holds once (m6's due date), or not at all when every role
    // repeats (m3, m4). With two ends it is shown by its start, with no span (m5).
    var list_root = parse_json_object(
        "{\"data\":[{\"milestone_id\":\"m2\",\"project_id\":\"p1\",\"card_id\":\"c2\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"2026-06-01\"}],\"kind\":null," +
        "\"description\":null,\"created_at\":1,\"updated_at\":1}," +
        "{\"milestone_id\":\"m3\",\"project_id\":\"p1\",\"card_id\":\"c2\",\"dates\":[]," +
        "\"kind\":null,\"description\":null,\"created_at\":1,\"updated_at\":1}," +
        "{\"milestone_id\":\"m4\",\"project_id\":\"p1\",\"card_id\":\"c2\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"2026-06-01\"},{\"role\":\"start\",\"date\":\"2026-06-02\"}]," +
        "\"kind\":null,\"description\":null,\"created_at\":1,\"updated_at\":1}," +
        "{\"milestone_id\":\"m5\",\"project_id\":\"p1\",\"card_id\":\"c2\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"2026-06-01\"},{\"role\":\"end\",\"date\":\"2026-06-02\"}," +
        "{\"role\":\"end\",\"date\":\"2026-06-03\"}]," +
        "\"kind\":null,\"description\":null,\"created_at\":1,\"updated_at\":1}," +
        "{\"milestone_id\":\"m6\",\"project_id\":\"p1\",\"card_id\":\"c2\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"2026-06-01\"},{\"role\":\"start\",\"date\":\"2026-06-02\"}," +
        "{\"role\":\"review_by\",\"date\":\"2026-06-09\"},{\"role\":\"due\",\"date\":\"2026-06-05\"}]," +
        "\"kind\":null,\"description\":null,\"created_at\":1,\"updated_at\":1}]}"
    );
    Gee.ArrayList<HolderLinux.Milestone> listed;
    try {
        listed = HolderLinux.ApiParsersCards.parse_milestones_response(list_root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(listed.size == 3);
    assert(listed[0].milestone_id == "m2");
    assert(listed[0].all_day);
    assert(listed[0].start_at == new DateTime.local(2026, 6, 1, 0, 0, 0).to_unix());
    assert(listed[0].end_at == null);
    assert(listed[0].kind == null);
    assert(listed[0].role == "start");
    assert(listed[0].has_span);
    assert(listed[0].display_kind() == null);
    assert(listed[1].milestone_id == "m5");
    assert(listed[1].role == "start");
    assert(listed[1].end_at == null);
    assert(!listed[1].has_span);
    assert(listed[2].milestone_id == "m6");
    assert(listed[2].role == "due");
    assert(listed[2].start_at == new DateTime.local(2026, 6, 5, 0, 0, 0).to_unix());
    assert(listed[2].all_day);
    assert(!listed[2].has_span);
    assert(listed[2].display_kind() == "Due");
    assert(HolderLinux.Milestone.role_words("review_by") == "Review by");
}

private void test_parse_card_history_page_and_comparison() {
    var page_root = parse_json_object(
        "{\"data\":{" +
        "\"head_oid\":\"head1\",\"next_cursor\":null,\"scan_limited\":true,\"entries\":[{" +
        "\"first_oid\":\"old1\",\"last_oid\":\"new1\",\"parent_oids\":[\"parent1\"]," +
        "\"visible_parent_oids\":[\"parent1\",\"parent2\"]," +
        "\"author\":{\"name\":\"Ezra\",\"email\":\"2+ezra9@users.noreply.github.com\",\"username\":\"ezra9\"}," +
        "\"started_at\":10,\"ended_at\":20,\"kind\":\"updated\"," +
        "\"summary\":\"Changed 2 lines\",\"commit_count\":3,\"is_merge\":true," +
        "\"saves\":[{\"oid\":\"old1\",\"parent_oids\":[\"parent1\"]," +
        "\"authored_at\":9,\"committed_at\":10,\"message\":\"First save\"},{" +
        "\"oid\":\"new1\",\"parent_oids\":[\"old1\"],\"authored_at\":19," +
        "\"committed_at\":20,\"message\":\"Final save\"}]}]}}"
    );
    HolderLinux.CardHistoryPage page;
    try {
        page = HolderLinux.ApiParsersCards.parse_card_history_page(page_root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(page.head_oid == "head1");
    assert(page.next_cursor == null);
    assert(page.scan_limited);
    assert(page.entries.length == 1);
    assert(page.entries[0].first_oid == "old1");
    assert(page.entries[0].parent_oids.length == 1);
    assert(page.entries[0].visible_parent_oids.length == 2);
    assert(page.entries[0].visible_parent_oids[0] == "parent1");
    assert(page.entries[0].visible_parent_oids[1] == "parent2");
    assert(page.entries[0].is_merge);
    assert(page.entries[0].author_name == "Ezra");
    assert(page.entries[0].author_label == "Ezra (@ezra9)");
    assert(page.entries[0].commit_count == 3);
    assert(page.entries[0].saves.length == 2);
    assert(page.entries[0].saves[0].oid == "old1");
    assert(page.entries[0].saves[1].parent_oids[0] == "old1");
    assert(page.entries[0].saves[0].authored_at == 9);
    assert(page.entries[0].saves[1].message == "Final save");

    var comparison_root = parse_json_object(
        "{\"data\":{" +
        "\"before\":{\"exists\":true,\"oid\":\"old1\",\"title\":\"Old\",\"body\":\"before\"}," +
        "\"after\":{\"exists\":true,\"oid\":\"head1\",\"title\":\"New\",\"body\":\"after\"}," +
        "\"summary\":\"Changed 1 line\",\"truncated\":false,\"added_tags\":[\"worms\"],\"removed_tags\":[],\"lines\":[" +
        "{\"origin\":\"-\",\"text\":\"before\",\"old_line\":1,\"new_line\":null}," +
        "{\"origin\":\"+\",\"text\":\"after\",\"old_line\":null,\"new_line\":1}]}}"
    );
    HolderLinux.CardHistoryComparison comparison;
    try {
        comparison = HolderLinux.ApiParsersCards.parse_card_history_comparison(comparison_root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(comparison.from_version.body == "before");
    assert(comparison.to_version.body == "after");
    assert(comparison.lines.length == 2);
    assert(comparison.added_tags.length == 1 && comparison.added_tags[0] == "worms");
    assert(comparison.removed_tags.length == 0);
    assert(comparison.lines[0].old_line == 1);
    assert(comparison.lines[0].new_line == null);
    assert(comparison.lines[1].origin == "+");
    assert(!comparison.truncated);
}

private void test_parse_card_history_attribution() {
    var root = parse_json_object("""{"data":{"head_oid":"b","next_cursor":null,"entries":[{
        "first_oid":"a","last_oid":"b","parent_oids":[],"visible_parent_oids":[],
        "author":{"name":"bob","email":"bob@example.org","attribution":{"state":"mixed"}},
        "started_at":10,"ended_at":20,"kind":"updated","summary":"Saved","commit_count":2,
        "is_merge":false,"saves":[{"oid":"a","parent_oids":[],"authored_at":0,"committed_at":10,
        "attribution":{"state":"resolved","identity_id":"one","display_name":"Robert Jones"}},
        {"oid":"b","parent_oids":["a"],"authored_at":19,"committed_at":20,
        "attribution":{"state":"ambiguous","identity_id":null,"display_name":null}}]}]}}""");
    try {
        var page = HolderLinux.ApiParsersCards.parse_card_history_page(root);
        var entry = page.entries[0];
        assert(entry.author_label == "Mixed attribution · bob");
        assert(entry.saves[0].authored_at == 0);
        assert(entry.saves[0].attribution.identity_id == "one");
        assert(entry.saves[0].attribution.display_name == "Robert Jones");
        assert(entry.saves[1].attribution.state == "ambiguous");
        entry.attribution = entry.saves[1].attribution;
        assert(entry.author_label == "Competing claims · bob");
        entry.attribution = new HolderLinux.HistoryAttribution("resolved", "one", " ");
        assert(entry.author_label == "bob");
        var unknown = new HolderLinux.HistoryAttribution("unknown");
        assert(HolderLinux.HistoryAttribution.label(unknown, "Holder", "holder@localhost", "") == "Anonymous");
        assert(HolderLinux.HistoryAttribution.label(null, "", "", "") == "Unknown author");
    } catch (Error e) {
        assert_not_reached();
    }
}

private void test_parse_card_history_missing_data_is_protocol_error() {
    bool page_error = false;
    bool comparison_error = false;
    try {
        HolderLinux.ApiParsersCards.parse_card_history_page(parse_json_object("{\"ok\":true}"));
    } catch (Error e) {
        page_error = e.message.contains("Missing data for card history response");
    }
    try {
        HolderLinux.ApiParsersCards.parse_card_history_comparison(parse_json_object("{\"ok\":true}"));
    } catch (Error e) {
        comparison_error = e.message.contains("Missing data for card history comparison");
    }
    assert(page_error);
    assert(comparison_error);
}

private void test_parse_project_history_page_supports_legacy_paths_and_reports_missing_data() {
    var root = parse_json_object(
        "{\"data\":{\"head_oid\":\"h1\",\"next_cursor\":\"n1\",\"scan_limited\":false,\"activities\":[{" +
        "\"oid\":\"o1\",\"parent_oids\":[\"p1\"],\"author\":{\"name\":\"Ezra\",\"email\":\"e@example.test\"}," +
        "\"committed_at\":5,\"message\":\"Edit\",\"is_merge\":false,\"affected_objects\":[" +
        "{\"kind\":\"card\",\"paths\":[\"cards/a.md\",\"cards/b.md\"]}," +
        "{\"kind\":\"resource\",\"items\":[{\"path\":\"r/1\",\"title\":\"One\",\"detail\":null}]}]}]}}"
    );
    HolderLinux.ProjectHistoryPage page;
    try {
        page = HolderLinux.ApiParsersCards.parse_project_history_page(root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(page.head_oid == "h1");
    assert(page.next_cursor == "n1");
    assert(!page.scan_limited);
    assert(page.activities.length == 1);
    var affected = page.activities[0].affected_objects;
    assert(affected.length == 2);
    assert(affected[0].items.length == 2);
    assert(affected[0].items[1].path == "cards/b.md");
    assert(affected[0].items[0].title == null);
    assert(affected[1].items[0].title == "One");

    bool missing = false;
    try {
        HolderLinux.ApiParsersCards.parse_project_history_page(parse_json_object("{\"ok\":true}"));
    } catch (Error e) {
        missing = e.message.contains("Missing data for project history response");
    }
    assert(missing);
}

private void test_parse_card_history_page_defaults_missing_saves_and_authored_at() {
    var root = parse_json_object(
        "{\"data\":{\"head_oid\":\"head1\",\"entries\":[" +
        "{\"first_oid\":\"f1\",\"last_oid\":\"l1\",\"parent_oids\":[\"p1\"],\"author\":{}," +
        "\"started_at\":1,\"ended_at\":2,\"kind\":\"updated\",\"summary\":\"s\",\"commit_count\":1,\"is_merge\":false}," +
        "{\"first_oid\":\"f2\",\"last_oid\":\"l2\",\"parent_oids\":[],\"author\":{}," +
        "\"started_at\":3,\"ended_at\":4,\"kind\":\"updated\",\"summary\":\"s\",\"commit_count\":1,\"is_merge\":false," +
        "\"saves\":[{\"oid\":\"l2\",\"parent_oids\":[],\"committed_at\":4}]}]}}"
    );
    HolderLinux.CardHistoryPage page;
    try {
        page = HolderLinux.ApiParsersCards.parse_card_history_page(root);
    } catch (Error e) {
        assert_not_reached();
    }
    assert(page.entries.length == 2);
    assert(page.entries[0].saves.length == 1);
    assert(page.entries[0].saves[0].oid == "l1");
    assert(page.entries[0].saves[0].committed_at == 2);
    assert(page.entries[1].saves[0].authored_at == 4);
    assert(page.entries[1].saves[0].message == "");
}

private void test_parse_milestones_and_calendar_missing_data_are_protocol_errors() {
    bool milestones = false;
    bool calendar = false;
    try {
        HolderLinux.ApiParsersCards.parse_milestones_response(parse_json_object("{\"ok\":true}"));
    } catch (Error e) {
        milestones = e.message.contains("Missing data for milestones response");
    }
    try {
        HolderLinux.ApiParsersCards.parse_project_calendar(parse_json_object("{\"ok\":true}"), "p1", 0, 1);
    } catch (Error e) {
        calendar = e.message.contains("Missing data for calendar response");
    }
    assert(milestones);
    assert(calendar);
}

public static int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/parsers/cards/parse-cards-full-and-defaults", test_parse_cards_full_and_defaults);
    Test.add_func("/parsers/cards/link-kinds-direction-labels", test_parse_link_kinds_preserves_order_and_direction_labels);
    Test.add_func("/parsers/cards/link-kinds-empty-catalog", test_parse_link_kinds_accepts_an_empty_catalog);
    Test.add_func("/parsers/cards/link-kinds-missing-data", test_parse_link_kinds_missing_data_is_protocol_error);
    Test.add_func("/parsers/cards/parse-cards-missing-data-protocol-error", test_parse_cards_missing_data_is_protocol_error);
    Test.add_func("/parsers/cards/card-detail-full-and-default", test_parse_card_detail_full_and_default);
    Test.add_func("/parsers/cards/project-tags", test_parse_project_tags);
    Test.add_func("/parsers/cards/card-detail-missing-data-protocol-error", test_parse_card_detail_missing_data_is_protocol_error);
    Test.add_func("/parsers/cards/card-links-and-link-defaults", test_parse_card_links_and_link_defaults);
    Test.add_func("/parsers/cards/card-links-missing-data-protocol-error", test_parse_card_links_missing_data_is_protocol_error);
    Test.add_func("/parsers/cards/card-move-result-full-and-defaults", test_parse_card_move_result_full_and_defaults);
    Test.add_func("/parsers/cards/card-move-result-missing-fields-protocol-error", test_parse_card_move_result_missing_fields_is_protocol_error);
    Test.add_func("/parsers/cards/project-calendar-and-milestones", test_parse_project_calendar_and_milestones);
    Test.add_func("/parsers/cards/card-history-attribution", test_parse_card_history_attribution);
    Test.add_func("/parsers/cards/card-history-page-and-comparison", test_parse_card_history_page_and_comparison);
    Test.add_func("/parsers/cards/card-history-missing-data-protocol-error", test_parse_card_history_missing_data_is_protocol_error);
    Test.add_func("/parsers/cards/project-history-legacy-paths-and-missing-data", test_parse_project_history_page_supports_legacy_paths_and_reports_missing_data);
    Test.add_func("/parsers/cards/card-history-defaults-missing-saves", test_parse_card_history_page_defaults_missing_saves_and_authored_at);
    Test.add_func("/parsers/cards/milestones-and-calendar-missing-data", test_parse_milestones_and_calendar_missing_data_are_protocol_errors);

    return Test.run();
}

}
