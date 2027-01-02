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

private HolderLinux.ApiClient make_client(FakeApiHttpTransport transport) {
    return new HolderLinux.ApiClient("http://127.0.0.1:8080", "token-123", transport);
}

private void test_list_cards_and_context_and_get_card() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"Card One\",\"rel_path\":\"cards/c1.md\",\"sort_key\":1.0,\"parent_card_id\":null,\"created_at\":1,\"updated_at\":2}],\"next_cursor\":null}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"name\":\"Project One\"}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"Card One\",\"rel_path\":\"cards/c1.md\",\"sort_key\":1.0,\"parent_card_id\":null,\"created_at\":1,\"updated_at\":2,\"child_count\":0}],\"next_cursor\":null}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"Card One\",\"content\":\"Hello\",\"updated_at\":10,\"written_by_ai\":true}}"
    );
    var client = make_client(transport);

    bool done_cards = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards.begin("p1", "tree", null, 10, (obj, res) => {
        try { cards = client.list_cards.end(res); } catch (Error e) { cards = null; }
        done_cards = true;
    });
    assert(wait_for_condition(() => done_cards));
    assert(cards != null);
    assert(cards.size == 1);
    assert(cards[0].card_id == "c1");
    assert(transport.last_uri.contains("/projects/p1/cards"));
    assert(transport.last_uri.contains("parent=roots"));
    assert(transport.last_uri.contains("limit=10"));

    bool done_ctx = false;
    HolderLinux.CardContextData? ctx = null;
    client.get_card_context.begin("p1", null, (obj, res) => {
        try { ctx = client.get_card_context.end(res); } catch (Error e) { ctx = null; }
        done_ctx = true;
    });
    assert(wait_for_condition(() => done_ctx));
    assert(ctx != null);
    assert(ctx.project.project_id == "p1");
    assert(ctx.cards.size == 1);
    assert(transport.last_uri.contains("/projects/p1/cards"));
    assert(transport.last_uri.contains("include_child_count=true"));

    bool done_card = false;
    HolderLinux.CardDetail? card = null;
    client.get_card.begin("p1", "c1", (obj, res) => {
        try { card = client.get_card.end(res); } catch (Error e) { card = null; }
        done_card = true;
    });
    assert(wait_for_condition(() => done_card));
    assert(card != null);
    assert(transport.last_uri.contains("/projects/p1/cards/c1"));
    assert(card.card_id == "c1");
    assert(card.content == "Hello");
    assert(card.written_by_ai);
}

private void test_tree_listing_follows_cursor() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"One\"}],\"next_cursor\":\"page two\"}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c2\",\"project_id\":\"p1\",\"title\":\"Two\"}],\"next_cursor\":null}}");
    var client = make_client(transport);
    bool done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards.begin("p1", "tree", null, 0, (obj, res) => {
        try { cards = client.list_cards.end(res); } catch (Error e) { cards = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(cards != null && cards.size == 2);
    assert(cards[1].card_id == "c2");
    assert(transport.last_uri.contains("cursor=page%20two"));
}

private void test_links_create_delete_and_list() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"source_project_id\":\"p1\",\"source_id\":\"c1\",\"target_project_id\":\"p1\",\"target_id\":\"c2\",\"target_type\":\"card\",\"kind\":\"ref\",\"label\":\"L\",\"created_at\":1}]}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"source_project_id\":\"p1\",\"source_id\":\"c2\",\"target_project_id\":\"p1\",\"target_id\":\"c1\",\"target_type\":\"card\",\"kind\":\"ref\",\"label\":\"B\",\"created_at\":2}]}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"source_project_id\":\"p1\",\"source_id\":\"c1\",\"target_project_id\":\"p1\",\"target_id\":\"r1\",\"target_type\":\"resource\",\"kind\":\"depends_on\",\"label\":\"critical\",\"created_at\":3}}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done_links = false;
    Gee.ArrayList<HolderLinux.CardLink>? links = null;
    client.list_card_links.begin("p1", "c1", (obj, res) => {
        try { links = client.list_card_links.end(res); } catch (Error e) { links = null; }
        done_links = true;
    });
    assert(wait_for_condition(() => done_links));
    assert(links != null);
    assert(links.size == 1);
    assert(links[0].to_card_id == "c2");

    bool done_back = false;
    Gee.ArrayList<HolderLinux.CardLink>? backlinks = null;
    client.list_card_backlinks.begin("p1", "c1", (obj, res) => {
        try { backlinks = client.list_card_backlinks.end(res); } catch (Error e) { backlinks = null; }
        done_back = true;
    });
    assert(wait_for_condition(() => done_back));
    assert(backlinks != null);
    assert(backlinks.size == 1);
    assert(backlinks[0].from_card_id == "c2");

    bool done_create = false;
    HolderLinux.CardLink? created = null;
    client.create_card_link.begin("p1", "c1", "r1", "depends_on", " critical ", "resource", (obj, res) => {
        try { created = client.create_card_link.end(res); } catch (Error e) { created = null; }
        done_create = true;
    });
    assert(wait_for_condition(() => done_create));
    assert(created != null);
    assert(created.to_type == "resource");
    assert(created.kind == "depends_on");
    assert(created.label == "critical");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.contains("/projects/p1/cards/c1/links"));

    bool done_delete = false;
    bool ok_delete = false;
    client.delete_card_link.begin("p1", "c1", "r1", " depends_on ", "resource", null, (obj, res) => {
        try { client.delete_card_link.end(res); ok_delete = true; } catch (Error e) { ok_delete = false; }
        done_delete = true;
    });
    assert(wait_for_condition(() => done_delete));
    assert(ok_delete);
    assert(transport.last_method == "DELETE");
}

private void test_create_link_missing_data_and_move_missing_data_are_protocol_errors() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done_link = false;
    bool got_link_protocol = false;
    client.create_card_link.begin("p1", "c1", "c2", "ref", null, "card", (obj, res) => {
        try { client.create_card_link.end(res); } catch (Error e) { got_link_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        done_link = true;
    });
    assert(wait_for_condition(() => done_link));
    assert(got_link_protocol);

    bool done_move = false;
    bool got_move_protocol = false;
    client.move_card.begin("p1", "c1", "before", "c2", null, (obj, res) => {
        try { client.move_card.end(res); } catch (Error e) { got_move_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        done_move = true;
    });
    assert(wait_for_condition(() => done_move));
    assert(got_move_protocol);
}

private const string SAVED_CARD =
    "{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"New Title\",\"content\":\"New Body\",\"revision\":\"rev-2\"}";

private void test_keep_both_card_versions() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"card\":" + SAVED_CARD + ",\"copy_card\":{\"card_id\":\"c-copy\"}}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card\":" + SAVED_CARD + ",\"copy_card\":null}}");
    transport.enqueue_read(409, "{\"ok\":false,\"error\":{\"code\":\"conflict\",\"message\":\"changed\"}}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);
    HolderLinux.KeptCardVersions? kept = null;
    Error? failure = null;
    for (int i = 0; i < 4; i++) {
        bool done = false;
        kept = null;
        failure = null;
        client.keep_both_card_versions.begin("p1", "c1", "rev-1", "New Title", "New Body", (obj, res) => {
            try { kept = client.keep_both_card_versions.end(res); } catch (Error e) { failure = e; }
            done = true;
        });
        assert(wait_for_condition(() => done));
        assert(transport.last_method == "POST");
        assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/keep-both"));
        if (i < 2) {
            assert(((!) kept).card.revision == "rev-2");
            assert(((!) kept).copy_id == (i == 0 ? "c-copy" : null));
        } else if (i == 2) {
            assert(failure is HolderLinux.ApiError.CONFLICT);
        } else {
            assert(failure is HolderLinux.ApiError.PROTOCOL);
        }
    }
}

private void test_move_card_to_project() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card\":{\"card_id\":\"new\"},"
        + "\"moved\":[{\"old_card_id\":\"c1\",\"new_card_id\":\"new\"},{\"old_card_id\":\"c2\",\"new_card_id\":\"n2\"}],"
        + "\"people_left_behind\":[\"ann\"],\"text_links_left_behind\":2}}");
    transport.enqueue_read(409, "{\"ok\":false,\"error\":{\"code\":\"conflict\",\"message\":\"no file\"}}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);
    for (int i = 0; i < 3; i++) {
        bool done = false;
        HolderLinux.CardsMoved? moved = null;
        Error? failure = null;
        client.move_card_to_project.begin("p1", "c1", "p2", (obj, res) => {
            try { moved = client.move_card_to_project.end(res); } catch (Error e) { failure = e; }
            done = true;
        });
        assert(wait_for_condition(() => done));
        assert(transport.last_method == "POST");
        assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/move-to-project"));
        if (i == 0) {
            assert(((!) moved).new_card_id == "new");
            assert(((!) moved).card_count == 2);
            assert(((!) moved).people_left_behind == 1);
            assert(((!) moved).describe("Plan", "Shopping")
                   == "Moved \"Plan\" to Shopping. A link to 1 person stayed behind. 2 [[links]] in the text no longer work.");
            assert(new HolderLinux.CardsMoved("new", 1, 0, 0).describe("Plan", "Shopping")
                   == "Moved \"Plan\" to Shopping.");
            assert(new HolderLinux.CardsMoved("new", 1, 0, 1).describe("Plan", "Shopping")
                   == "Moved \"Plan\" to Shopping. 1 [[link]] in the text no longer works.");
        } else {
            assert(i == 1 ? failure is HolderLinux.ApiError.CONFLICT : failure is HolderLinux.ApiError.PROTOCOL);
        }
    }
}

private void test_merge_text() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"text\":\"both\"}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"text\":null}}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);
    string?[] texts = {};
    bool refused = false;
    for (int i = 0; i < 3; i++) {
        bool done = false;
        client.merge_text.begin("base", "mine", "theirs", (obj, res) => {
            try { texts += client.merge_text.end(res); } catch (Error e) { refused = e is HolderLinux.ApiError.PROTOCOL; }
            done = true;
        });
        assert(wait_for_condition(() => done));
        assert(transport.last_uri.has_suffix("/text/merge"));
    }
    assert(texts.length == 2 && texts[0] == "both" && texts[1] == null);
    assert(refused);
}

private void test_create_update_position_and_move_card_success() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card_id\":\"c-new\"}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":" + SAVED_CARD + "}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c1\",\"parent_card_id\":null,\"sort_key\":10.5}}"
    );
    var client = make_client(transport);

    bool done_create = false;
    string created = "";
    client.create_card.begin("p1", "Title", "Body", "parent-1", true, (obj, res) => {
        try { created = client.create_card.end(res); } catch (Error e) { created = ""; }
        done_create = true;
    });
    assert(wait_for_condition(() => done_create));
    assert(created == "c-new");
    assert(transport.last_uri.contains("/projects/p1/cards"));

    bool done_update = false;
    bool ok_update = false;
    client.update_card.begin("p1", "c1", "New Title", "New Body", 100, "rev-1", (obj, res) => {
        try { ok_update = client.update_card.end(res).revision == "rev-2"; } catch (Error e) { ok_update = false; }
        done_update = true;
    });
    assert(wait_for_condition(() => done_update));
    assert(ok_update);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.contains("/projects/p1/cards/c1"));

    bool done_pos = false;
    bool ok_pos = false;
    client.update_card_position.begin("p1", "c1", null, 1.25, 101, (obj, res) => {
        try { client.update_card_position.end(res); ok_pos = true; } catch (Error e) { ok_pos = false; }
        done_pos = true;
    });
    assert(wait_for_condition(() => done_pos));
    assert(ok_pos);
    assert(transport.last_method == "PATCH");

    bool done_move = false;
    HolderLinux.CardMoveResult? moved = null;
    client.move_card.begin("p1", "c1", "to_start", null, null, (obj, res) => {
        try { moved = client.move_card.end(res); } catch (Error e) { moved = null; }
        done_move = true;
    });
    assert(wait_for_condition(() => done_move));
    assert(moved != null);
    assert(transport.last_uri.contains("/projects/p1/cards/c1/move"));
    assert(moved.card_id == "c1");
    assert(moved.sort_key == 10.5);
}

private void test_delete_card_sends_delete_to_card_path() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done_delete = false;
    bool ok_delete = false;
    client.delete_card.begin("p 1", "c 1/2", false, (obj, res) => {
        try { client.delete_card.end(res); ok_delete = true; } catch (Error e) { ok_delete = false; }
        done_delete = true;
    });

    assert(wait_for_condition(() => done_delete));
    assert(ok_delete);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.contains("/projects/p%201/cards/c%201%2F2"));
    assert(!transport.last_uri.contains("children="));

    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    done_delete = false;
    client.delete_card.begin("p 1", "c 1/2", true, (obj, res) => {
        try { client.delete_card.end(res); ok_delete = true; } catch (Error e) { ok_delete = false; }
        done_delete = true;
    });
    assert(wait_for_condition(() => done_delete));
    assert(ok_delete);
    assert(transport.last_uri.contains("/projects/p%201/cards/c%201%2F2?children=trash_subtree"));
}

private void test_project_tags_and_cards_with_tag() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"tag\":\"android\",\"card_count\":2}]}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"Tagged\",\"updated_at\":2}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool tags_done = false;
    Gee.ArrayList<HolderLinux.TagCount>? tags = null;
    client.list_project_tags.begin("p 1", (obj, res) => {
        try { tags = client.list_project_tags.end(res); } catch (Error e) { tags = null; }
        tags_done = true;
    });
    assert(wait_for_condition(() => tags_done));
    assert(tags != null && tags.size == 1);
    assert(tags[0].tag == "android");
    assert(transport.last_uri.contains("/projects/p%201/tags"));

    bool cards_done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards_with_tag.begin("p1", "android/mobile", (obj, res) => {
        try { cards = client.list_cards_with_tag.end(res); } catch (Error e) { cards = null; }
        cards_done = true;
    });
    assert(wait_for_condition(() => cards_done));
    assert(cards != null && cards.size == 1);
    assert(cards[0].title == "Tagged");
    assert(transport.last_uri.contains("/projects/p1/cards?"));
    assert(transport.last_uri.contains("tag=android%2Fmobile"));
}

private void test_list_link_kinds_reads_the_catalog() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"kind\":\"depends_on\",\"forward_label\":\"Depends on\",\"reverse_label\":\"Required by\"}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.LinkKindLabels>? kinds = null;
    client.list_link_kinds.begin((obj, res) => {
        try { kinds = client.list_link_kinds.end(res); } catch (Error e) { kinds = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(kinds != null && kinds.size == 1);
    assert(kinds[0].kind == "depends_on");
    assert(kinds[0].forward_label == "Depends on");
    assert(kinds[0].reverse_label == "Required by");
    assert(transport.last_method == "GET");
    assert(transport.last_uri.has_suffix("/link-kinds"));
}

private void test_card_context_follows_cursor() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"name\":\"Project One\"}}");
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"One\",\"rel_path\":\"cards/c1.md\",\"sort_key\":1.0,\"parent_card_id\":null,\"created_at\":1,\"updated_at\":2,\"child_count\":0}],\"next_cursor\":\"page two\"}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c2\",\"project_id\":\"p1\",\"title\":\"Two\",\"rel_path\":\"cards/c2.md\",\"sort_key\":2.0,\"parent_card_id\":null,\"created_at\":3,\"updated_at\":4,\"child_count\":1}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardContextData? ctx = null;
    client.get_card_context.begin("p1", null, (obj, res) => {
        try { ctx = client.get_card_context.end(res); } catch (Error e) { ctx = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(ctx != null && ctx.cards.size == 2);
    assert(ctx.cards[0].card_id == "c1");
    assert(ctx.cards[1].card_id == "c2");
    assert(transport.last_uri.contains("cursor=page%20two"));
}

private void test_count_card_children_counts_every_type_and_page() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[{},{}],\"next_cursor\":\"page two\"}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[{}],\"next_cursor\":null}}");
    var client = make_client(transport);

    int count = -1;
    client.count_card_children.begin("p 1", "c1", (obj, res) => {
        try { count = client.count_card_children.end(res); } catch (Error e) { count = -2; }
    });
    assert(wait_for_condition(() => count != -1));
    assert(count == 3);
    assert(transport.last_uri.contains("/projects/p%201/cards?"));
    assert(transport.last_uri.contains("parent=c1"));
    assert(transport.last_uri.contains("card_type=any"));
    assert(transport.last_uri.contains("cursor=page%20two"));
}

private void test_cards_with_tag_follows_cursor() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"First\",\"updated_at\":2}],\"next_cursor\":\"page two\"}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c2\",\"project_id\":\"p1\",\"title\":\"Second\",\"updated_at\":1}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards_with_tag.begin("p1", "android", (obj, res) => {
        try { cards = client.list_cards_with_tag.end(res); } catch (Error e) { cards = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(cards != null && cards.size == 2);
    assert(cards[0].title == "First");
    assert(cards[1].title == "Second");
    assert(transport.last_uri.contains("cursor=page%20two"));
    assert(transport.last_uri.contains("tag=android"));
}

private void test_calendar_and_milestone_endpoints() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"milestones\":[],\"created_cards\":[],\"updated_cards\":[]}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":[{\"milestone_id\":\"m1\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"2026-06-01\"}],\"kind\":null," +
        "\"description\":null,\"created_at\":1,\"updated_at\":1}]}");
    transport.enqueue_read(201,
        "{\"ok\":true,\"data\":{\"milestone_id\":\"m2\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"datetime\":\"1970-01-01T00:05:00Z\"}," +
        "{\"role\":\"end\",\"datetime\":\"1970-01-01T00:06:00Z\"}],\"kind\":\"Service\"," +
        "\"description\":\"Boiler\",\"created_at\":2,\"updated_at\":2}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"milestone_id\":\"m2\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"date\":\"1970-01-01\"}],\"kind\":null," +
        "\"description\":null,\"created_at\":2,\"updated_at\":3}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":[]}");
    var client = make_client(transport);

    bool calendar_done = false;
    HolderLinux.ProjectCalendar? calendar = null;
    client.get_project_calendar.begin("p1", 100, 500, (obj, res) => {
        try { calendar = client.get_project_calendar.end(res); } catch (Error e) { calendar = null; }
        calendar_done = true;
    });
    assert(wait_for_condition(() => calendar_done));
    assert(calendar != null && calendar.project_id == "p1");
    assert(calendar.from_epoch == 100 && calendar.to_epoch == 500);
    assert(transport.last_uri.contains("/projects/p1/calendar"));
    // Only the window's days, where the app is; the daemon works out their instants.
    assert(!transport.last_uri.contains("first_instant"));
    assert(!transport.last_uri.contains("last_instant"));
    assert(transport.last_uri.contains(
        "first_day=" + new DateTime.from_unix_local(100).format("%Y-%m-%d")));
    assert(transport.last_uri.contains(
        "last_day=" + new DateTime.from_unix_local(500).format("%Y-%m-%d")));

    bool list_done = false;
    Gee.ArrayList<HolderLinux.Milestone>? milestones = null;
    client.list_card_milestones.begin("p1", "c1", (obj, res) => {
        try { milestones = client.list_card_milestones.end(res); } catch (Error e) { milestones = null; }
        list_done = true;
    });
    assert(wait_for_condition(() => list_done));
    assert(milestones != null && milestones.size == 1);
    assert(transport.last_uri.contains("/projects/p1/cards/c1/milestones"));

    bool add_done = false;
    HolderLinux.Milestone? added = null;
    client.add_card_milestone.begin("p1", "c1", 300, 360, false, " Service ", " Boiler ", (obj, res) => {
        try { added = client.add_card_milestone.end(res); } catch (Error e) { added = null; }
        add_done = true;
    });
    assert(wait_for_condition(() => add_done));
    assert(added != null && added.kind == "Service");
    assert(added.start_at == 300 && added.end_at == 360);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.contains("/projects/p1/cards/c1/milestones"));

    bool update_done = false;
    HolderLinux.Milestone? updated = null;
    client.update_card_milestone.begin(
        (!) added, 320, null, true, null, null,
        (obj, res) => {
            try { updated = client.update_card_milestone.end(res); }
            catch (Error e) { updated = null; }
            update_done = true;
        }
    );
    assert(wait_for_condition(() => update_done));
    assert(updated != null);
    assert(updated.milestone_id == "m2");
    assert(updated.created_at == 2);
    assert(updated.updated_at == 3);
    assert(updated.end_at == null);
    assert(updated.all_day);
    assert(updated.kind == null);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.contains("/projects/p1/cards/c1/milestones/m2"));

    bool delete_done = false;
    bool failed = true;
    client.remove_card_milestone.begin("p1", "c1", "m2", (obj, res) => {
        try { client.remove_card_milestone.end(res); failed = false; } catch (Error e) { failed = true; }
        delete_done = true;
    });
    assert(wait_for_condition(() => delete_done));
    assert(!failed);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.contains("/projects/p1/cards/c1/milestones/m2"));
}

// A change to a milestone's start and end keeps its other dates.
private void test_milestone_body_keeps_other_dates() {
    var kept = parse_json_object(
        "{\"dates\":[{\"role\":\"start\",\"date\":\"2026-01-01\"},{\"role\":\"due\",\"date\":\"2026-02-01\"}," +
        "{\"role\":\"end\",\"date\":\"2026-01-03\"},{\"role\":\"done\",\"datetime\":\"2026-02-02T10:00:00Z\"}]}"
    ).get_array_member("dates");
    var start = new DateTime.local(2026, 3, 1, 0, 0, 0).to_unix();
    var body = parse_json_object(
        HolderLinux.ApiClientCardsEndpoints.milestone_body(kept, start, null, true, " Exam ", "")
    );
    var dates = body.get_array_member("dates");
    assert(dates.get_length() == 3);
    assert(dates.get_object_element(0).get_string_member("role") == "start");
    assert(dates.get_object_element(0).get_string_member("date") == "2026-03-01");
    assert(dates.get_object_element(1).get_string_member("role") == "due");
    assert(dates.get_object_element(2).get_string_member("datetime") == "2026-02-02T10:00:00Z");
    assert(body.get_string_member("kind") == "Exam");
    assert(body.get_member("description").get_node_type() == Json.NodeType.NULL);

    // An instant is written in local time, with its offset.
    var timed = parse_json_object(
        HolderLinux.ApiClientCardsEndpoints.milestone_body(null, 300, 360, false, null, null)
    ).get_array_member("dates");
    assert(timed.get_length() == 2);
    var start_value = new DateTime.from_iso8601(timed.get_object_element(0).get_string_member("datetime"), null);
    assert(start_value != null && ((!) start_value).to_unix() == 300);
    assert(timed.get_object_element(1).get_string_member("role") == "end");

    // Without a span, only the shown date changes, in place and under its own role.
    var unspanned = parse_json_object(
        HolderLinux.ApiClientCardsEndpoints.milestone_body(kept, start, 400, true, null, null, "due", false)
    ).get_array_member("dates");
    assert(unspanned.get_length() == 4);
    assert(unspanned.get_object_element(0).get_string_member("date") == "2026-01-01");
    assert(unspanned.get_object_element(1).get_string_member("role") == "due");
    assert(unspanned.get_object_element(1).get_string_member("date") == "2026-03-01");
    assert(unspanned.get_object_element(2).get_string_member("date") == "2026-01-03");
    assert(unspanned.get_object_element(3).get_string_member("datetime") == "2026-02-02T10:00:00Z");
}

private void test_tag_assignment_endpoints() {
    var transport = new FakeApiHttpTransport();
    var client = make_client(transport);
    var response = """{"ok":true,"data":[{
        "assignment_id":"one task","project_id":"garden","project_name":"Home","card_ids":["peas","rose"],
        "tags":["green"],"runner_id":"auto-local","model":"acorn","account":"me","expires_at":1234,
        "max_calls":2,"max_changes":2,"too_long_card_ids":[],"calls":0,"changed":0,"processed":0,"status":"preview","confirmation":"yes"
    }]}""";
    var mixed = response.replace("\"max_calls\":2,\"max_changes\":2,\"too_long_card_ids\":[]",
        "\"max_calls\":1,\"max_changes\":1,\"too_long_card_ids\":[\"rose\"]");
    try {
        var preview = HolderLinux.ApiParsersCards.parse_assignment_permission(parse_json_object(mixed));
        assert(preview.max_changes == 1 && preview.too_long_card_ids[0] == "rose");
    } catch (Error e) { assert_not_reached(); }
    string[] invalid = {
        response.replace("\"too_long_card_ids\":[],", ""),
        mixed.replace("[\"rose\"]", "[\"another\"]"),
        mixed.replace("[\"rose\"]", "[\"rose\",\"rose\"]"),
        mixed.replace("[\"rose\"]", "null"),
        mixed.replace("[\"rose\"]", "[42]"),
        mixed.replace("\"max_calls\":1", "\"max_calls\":2")
    };
    foreach (var body in invalid) {
        try {
            HolderLinux.ApiParsersCards.parse_assignment_permission(parse_json_object(body));
            assert_not_reached();
        } catch (Error e) { assert(e is HolderLinux.ApiError.PROTOCOL); }
    }
    transport.enqueue_read(200, response);
    HolderLinux.AssignmentPermission? grant = null;
    bool done = false;
    client.preview_tags.begin("garden", {"peas","rose"}, {"green"}, "auto-local", "acorn", (obj, res) => {
        try { grant = client.preview_tags.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "POST" && transport.last_uri.has_suffix("/ai/tag-assignments/preview"));
    assert(grant != null && grant.card_ids.length == 2 && grant.tags[0] == "green");
    assert(grant.confirmation == "yes" && grant.status == "preview" && grant.max_calls == 2);
    transport.enqueue_read(200, response.replace("preview", "locked"));
    done = false;
    client.run_assignment.begin((!) grant, (obj, res) => {
        try { grant = client.run_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/tag-assignments/one%20task/run") && grant.active());
    transport.enqueue_read(200, response.replace("preview", "revoked"));
    done = false;
    client.stop_assignment.begin((!) grant, true, (obj, res) => {
        try { grant = client.stop_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/tag-assignments/one%20task/stop") && !grant.active());
    transport.enqueue_read(200, """{"ok":true,"data":[]}""");
    done = false;
    transport.enqueue_read(200, """{"ok":true,"data":[]}""");
    transport.enqueue_read(200, """{"ok":true,"data":[]}""");
    client.assignment_permission.begin((obj, res) => {
        try { grant = client.assignment_permission.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "GET" && grant == null);
    assert(transport.last_uri.has_suffix("/ai/summary-assignments"));

    var link_response = response.replace("\"tags\":[\"green\"]",
        "\"target_id\":\"dest\",\"target_title\":\"Plants\",\"source_titles\":[\"Peas\",\"Rose\"]");
    transport.enqueue_read(200, link_response);
    done = false;
    client.preview_links.begin("garden", {"peas", "rose"}, "dest", "auto-local", "acorn", (obj, res) => {
        try { grant = client.preview_links.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/link-assignments/preview") && grant.links());
    assert(grant.source_titles[1] == "Rose" && grant.target_id == "dest" && grant.target_title == "Plants");
    transport.enqueue_read(200, link_response.replace("preview", "locked"));
    done = false;
    client.run_assignment.begin((!) grant, (obj, res) => {
        try { grant = client.run_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/link-assignments/one%20task/run") && grant.active());
    transport.enqueue_read(200, link_response.replace("preview", "revoked"));
    done = false;
    client.stop_assignment.begin((!) grant, true, (obj, res) => {
        try { grant = client.stop_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/link-assignments/one%20task/stop") && !grant.active());

    var mixed_links = mixed.replace("\"tags\":[\"green\"]",
        "\"target_id\":\"dest\",\"target_title\":\"Plants\",\"source_titles\":[\"Peas\",\"Rose\"]");
    try {
        var preview = HolderLinux.ApiParsersCards.parse_assignment_permission(
            parse_json_object(mixed_links), false, HolderLinux.AssignmentKind.LINKS);
        assert(preview.max_calls == 1 && preview.too_long_card_ids[0] == "rose");
    } catch (Error e) { assert_not_reached(); }
    var summary_response = mixed_links.replace("target_id", "parent_id").replace("target_title", "parent_title");
    transport.enqueue_read(200, summary_response);
    done = false;
    client.preview_summaries.begin("garden", {"peas", "rose"}, "dest", "auto-local", "acorn", (obj, res) => {
        try { grant = client.preview_summaries.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/summary-assignments/preview") && grant.summaries());
    assert(grant.max_calls == 1 && grant.max_changes == 1 && "rose" in grant.too_long_card_ids);
    assert(grant.target_id == "dest" && grant.target_title == "Plants");
    transport.enqueue_read(200, summary_response.replace("preview", "locked"));
    done = false;
    client.run_assignment.begin((!) grant, (obj, res) => {
        try { grant = client.run_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/summary-assignments/one%20task/run") && grant.active());
    transport.enqueue_read(200, """{"ok":true,"data":[]}""");
    transport.enqueue_read(200, """{"ok":true,"data":[]}""");
    transport.enqueue_read(200, summary_response.replace("preview", "locked"));
    done = false;
    client.assignment_permission.begin((obj, res) => {
        try { grant = client.assignment_permission.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(grant.summaries() && grant.active() && grant.target_id == "dest");
    transport.enqueue_read(200, summary_response.replace("preview", "stopped"));
    done = false;
    client.stop_assignment.begin((!) grant, false, (obj, res) => {
        try { grant = client.stop_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.has_suffix("/ai/summary-assignments/one%20task/stop") && !grant.active());
}

private void test_assignment_history_endpoint() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, """{"ok":true,"next_cursor":"next","data":[{
        "assignment_id":"id","assistant":"acorn","approved_by":"alex","approved_at":17000,
        "changes":[{"kind":"link","card_id":"start","target_id":"end","status":"added",
                    "commit_oid":"first","undo_status":"undone","undo_oid":"second"}]},
        {"assignment_id":"batch","assistant":"acorn","approved_by":"alex","approved_at":16000,
         "delegation_status":"completed","changes":[{"kind":"create","card_id":"child","source_id":"original",
                    "target_id":"parent","status":"created","commit_oid":"third","undo_status":"","undo_oid":""}]}]}""");
    var client = make_client(transport);
    HolderLinux.AssignmentPage? page = null;
    bool done = false;
    client.list_assignments.begin("project one", "older", (obj, res) => {
        try { page = client.list_assignments.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "GET" && transport.last_uri.contains("/ai/assignments?"));
    assert(transport.last_uri.contains("project_id=project%20one") && transport.last_uri.contains("cursor=older"));
    assert(page != null && page.next_cursor == "next" && page.entries.length == 2);
    var creation = page.entries[1].changes[0];
    assert(creation.card_id == "child" && creation.target_id == "parent" && creation.source_id == "original");
    var entry = page.entries[0];
    assert(entry.assignment_id == "id" && entry.approved_at == 17000 && entry.changes.length == 1);
    var change = entry.changes[0];
    assert(change.card_id == "start" && change.target_id == "end");
    assert(change.commit_oid == "first" && change.undo_oid == "second" && change.undo_status == "undone");
    transport.enqueue_read(200, """{"ok":true,"data":{"preview":"checked","head_oid":"new",
        "changes":[{"commit_oid":"first","status":"ready","title":"Notes","value":"end","target_title":"Garden"}]}}""");
    HolderLinux.AssignmentUndo? preview = null;
    done = false;
    client.undo_assignment.begin("project one", "this one", {"first"}, "", {}, (obj, res) => {
        try { preview = client.undo_assignment.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "POST" && transport.last_uri.contains("/ai/assignments/this%20one/undo"));
    assert(preview != null && preview.preview == "checked" && preview.head_oid == "new");
    assert(preview.changes[0].title == "Notes" && preview.changes[0].value == "end");
    assert(preview.changes[0].target_title == "Garden");
}

private void test_history_author_evidence() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, """{"ok":true,"data":{"state":"ambiguous","identity_id":null,
        "claim_ids":["c1","c2"]}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"claim_id":"c1","property":"git_author",
        "value":{"text":"B. Jones <b+1@example.org>"},"withdrawn":false,"subject":{"object_id":"p1"},
        "validity":{"kind":"from","valid_from":0,"duration_seconds":20},"corrects":"old",
        "asserted_by":"reviewer","source":{"object_type":"card","object_id":"note"}}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"claim_id":"c2","property":"git_author",
        "value":{"text":"B. Jones <b+1@example.org>"},"withdrawn":false,"subject":{"object_id":"p2"},
        "validity":{"kind":"until","valid_until":30}}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"next_cursor":"older","items":[
        {"state":"ambiguous"},{"state":"resolved","identity_id":"p1","display_name":"Robert Jones",
         "commit_count":2,"authors":[{"name":"bob","email":"bob@example.org"}]}]}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"preferred_name_claim_id":"preferred"}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"withdrawn":false,"value":{"text":"Robert Jones"}}}""");
    var client = make_client(transport);
    bool done = false;
    HolderLinux.HistoryAuthorEvidence? result = null;
    client.history_author_evidence.begin("house", "B. Jones", "b+1@example.org", 10, (obj, res) => {
        try { result = client.history_author_evidence.end(res); } catch (Error e) { assert_not_reached(); }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.uris[0].contains("/projects/house/git-authors/resolve?"));
    assert(transport.uris[0].contains("authored_at=10"));
    assert(transport.uris[0].contains("b%2B1"));
    assert(transport.uris[3].has_suffix("/git-contributors"));
    assert(transport.uris[4].has_suffix("/identities/p2"));
    var evidence = (!) result;
    assert(evidence.state == "ambiguous" && evidence.partial_directory && evidence.claims.length == 2);
    var first = evidence.claims[0];
    var second = evidence.claims[1];
    assert(first.identity_id != second.identity_id && first.display_name == "Robert Jones");
    assert(second.display_name == first.display_name);
    assert(first.valid_from == 0 && first.valid_until == 20 && second.valid_until == 30);
    assert(first.source == "card note" && first.corrects == "old" && first.asserted_by == "reviewer");
    assert(first.authors[0] == "bob <bob@example.org>" && first.commit_count == 2);
    assert(second.authors.length == 0);
}

private void test_card_history_endpoints() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"head_oid\":\"project-head\",\"next_cursor\":null," +
        "\"scan_limited\":false,\"activities\":[{\"oid\":\"project-head\"," +
        "\"parent_oids\":[],\"author\":{\"name\":\"Ezra\",\"email\":\"e@test\"," +
        "\"attribution\":{\"state\":\"resolved\",\"identity_id\":\"p1\",\"display_name\":\"E. Jones\"}}," +
        "\"authored_at\":1,\"committed_at\":2,\"message\":\"Attach\"," +
        "\"affected_objects\":[{\"kind\":\"resource\",\"paths\":[\"resources/a.json\"]," +
        "\"items\":[{\"path\":\"resources/a.json\",\"title\":\"Example resource\",\"detail\":\"Attachment: a.pdf\"}]},{\"kind\":\"ai_data\",\"paths\":[\"ai_messages/a.md\"]," +
        "\"items\":[{\"path\":\"ai_messages/a.md\",\"title\":\"Release review\",\"detail\":\"user: Can you review?\"}]},{\"kind\":\"project_settings\",\"paths\":[\".holder/privacy.json\"]," +
        "\"items\":[{\"path\":\".holder/privacy.json\",\"title\":\"Privacy settings\",\"detail\":\"Mode: plain Git\"}]}]," +
        "\"is_merge\":false}]}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"head_oid\":\"head\",\"entries\":[{" +
        "\"first_oid\":\"old\",\"last_oid\":\"head\",\"parent_oids\":[\"parent\"]," +
        "\"visible_parent_oids\":[\"parent\"]," +
        "\"author\":{\"name\":\"Ezra\",\"email\":\"ezra@example.test\"}," +
        "\"started_at\":1,\"ended_at\":2,\"kind\":\"updated\",\"summary\":\"Changed\"," +
        "\"commit_count\":2,\"is_merge\":false,\"saves\":[{" +
        "\"oid\":\"old\",\"parent_oids\":[\"parent\"],\"authored_at\":1," +
        "\"committed_at\":1,\"message\":\"First save\"},{" +
        "\"oid\":\"head\",\"parent_oids\":[\"old\"],\"authored_at\":2," +
        "\"committed_at\":2,\"message\":\"Final save\"}]}]," +
        "\"next_cursor\":\"older\"}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"before\":{\"exists\":true,\"oid\":\"old\"," +
        "\"title\":\"Card\",\"body\":\"Before\"},\"after\":{\"exists\":true," +
        "\"oid\":\"head\",\"title\":\"Card\",\"body\":\"After\"}," +
        "\"summary\":\"Changed card\",\"lines\":[],\"truncated\":false}}");
    transport.enqueue_read(200,
        "{\"ok\":true,\"data\":{\"before\":{\"exists\":false,\"oid\":\"\"," +
        "\"title\":\"\",\"body\":\"\"},\"after\":{\"exists\":true," +
        "\"oid\":\"created\",\"title\":\"Card\",\"body\":\"After\"}," +
        "\"summary\":\"Card created\",\"lines\":[],\"truncated\":false}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card_id\":\"card/one\"}}");
    var client = make_client(transport);

    bool project_done = false;
    HolderLinux.ProjectHistoryPage? project_page = null;
    client.list_project_history.begin("project one", 25, "cursor oid", "resource", (obj, res) => {
        try { project_page = client.list_project_history.end(res); } catch (Error e) { project_page = null; }
        project_done = true;
    });
    assert(wait_for_condition(() => project_done));
    assert(project_page != null && ((!) project_page).activities.length == 1);
    assert(((!) project_page).activities[0].author_label == "E. Jones");
    assert(((!) project_page).activities[0].author_name == "Ezra");
    assert(((!) project_page).activities[0].authored_at == 1);
    assert(((!) project_page).activities[0].affected_objects[0].kind == "resource");
    assert(((!) project_page).activities[0].affected_objects[0].items[0].title == "Example resource");
    assert(((!) project_page).activities[0].affected_objects[0].items[0].detail == "Attachment: a.pdf");
    assert(((!) project_page).activities[0].affected_objects[1].kind == "ai_data");
    assert(((!) project_page).activities[0].affected_objects[1].items[0].title == "Release review");
    assert(((!) project_page).activities[0].affected_objects[2].kind == "project_settings");
    assert(((!) project_page).activities[0].affected_objects[2].items[0].detail == "Mode: plain Git");
    assert(transport.last_uri.contains("/projects/project%20one/history"));
    assert(transport.last_uri.contains("kind=resource"));

    bool list_done = false;
    HolderLinux.CardHistoryPage? page = null;
    client.list_card_history.begin("project one", "card/one", 25, "cursor oid", (obj, res) => {
        try { page = client.list_card_history.end(res); } catch (Error e) { page = null; }
        list_done = true;
    });
    assert(wait_for_condition(() => list_done));
    assert(page != null && page.next_cursor == "older");
    assert(((!) page).entries[0].visible_parent_oids.length == 1);
    assert(((!) page).entries[0].visible_parent_oids[0] == "parent");
    assert(((!) page).entries[0].saves.length == 2);
    assert(((!) page).entries[0].saves[0].oid == "old");
    assert(((!) page).entries[0].saves[1].message == "Final save");
    assert(transport.last_uri.contains("/projects/project%20one/history/cards/card%2Fone"));
    assert(transport.last_uri.contains("limit=25"));
    assert(transport.last_uri.contains("cursor=cursor%20oid"));

    bool compare_done = false;
    HolderLinux.CardHistoryComparison? comparison = null;
    client.compare_card_history.begin(
        "project one", "card/one", "old", "head", "since", (obj, res) => {
            try { comparison = client.compare_card_history.end(res); }
            catch (Error e) { comparison = null; }
            compare_done = true;
        }
    );
    assert(wait_for_condition(() => compare_done));
    assert(comparison != null && ((!) comparison).to_version.body == "After");
    assert(transport.last_uri.contains("/projects/project%20one/history/cards/card%2Fone/compare"));
    assert(transport.last_uri.contains("from_oid=old"));
    assert(transport.last_uri.contains("to_oid=head"));
    assert(transport.last_uri.contains("mode=since"));

    compare_done = false;
    client.compare_card_history.begin(
        "project one", "card/one", null, "created", "change", (obj, res) => {
            try { comparison = client.compare_card_history.end(res); }
            catch (Error e) { comparison = null; }
            compare_done = true;
        }
    );
    assert(wait_for_condition(() => compare_done));
    assert(comparison != null);
    assert(!transport.last_uri.contains("from_oid="));
    assert(transport.last_uri.contains("to_oid=created"));
    assert(transport.last_uri.contains("mode=change"));

    bool restore_done = false;
    bool restored = false;
    client.restore_card_history.begin("project one", "card/one", "restore oid", (obj, res) => {
        try { restored = client.restore_card_history.end(res); } catch (Error e) { restored = false; }
        restore_done = true;
    });
    assert(wait_for_condition(() => restore_done));
    assert(restored);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.contains("/projects/project%20one/history/cards/card%2Fone/restore"));
    assert(transport.last_uri.contains("oid=restore%20oid"));
}

private void test_milestone_endpoints_report_missing_data_and_trim_update_text() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"milestone_id\":\"m3\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[{\"role\":\"start\",\"datetime\":\"1970-01-01T00:00:10Z\"}],\"kind\":\"Service\"," +
        "\"description\":\"Boiler\",\"created_at\":1,\"updated_at\":2}}"
    );
    // A milestone the calendar cannot show is not a valid answer to a change made here.
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"milestone_id\":\"m3\",\"project_id\":\"p1\",\"card_id\":\"c1\"," +
        "\"dates\":[],\"kind\":null,\"description\":null,\"created_at\":1,\"updated_at\":2}}"
    );
    var client = make_client(transport);
    var milestone = new HolderLinux.Milestone("m1", "c1", 10, null, false, null, null, 1, 1);
    milestone.project_id = "p1";

    bool create_done = false;
    bool create_protocol = false;
    client.add_card_milestone.begin("p1", "c1", 10, null, false, null, null, (obj, res) => {
        try { client.add_card_milestone.end(res); }
        catch (Error e) { create_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        create_done = true;
    });
    assert(wait_for_condition(() => create_done));
    assert(create_protocol);

    bool remove_done = false;
    bool remove_protocol = false;
    client.remove_card_milestone.begin("p1", "c1", "m1", (obj, res) => {
        try { client.remove_card_milestone.end(res); }
        catch (Error e) { remove_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        remove_done = true;
    });
    assert(wait_for_condition(() => remove_done));
    assert(remove_protocol);

    bool update_done = false;
    bool update_protocol = false;
    client.update_card_milestone.begin(milestone, 10, null, false, null, null, (obj, res) => {
        try { client.update_card_milestone.end(res); }
        catch (Error e) { update_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        update_done = true;
    });
    assert(wait_for_condition(() => update_done));
    assert(update_protocol);

    bool trimmed_done = false;
    HolderLinux.Milestone? updated = null;
    client.update_card_milestone.begin(milestone, 10, null, false, " Service ", " Boiler ", (obj, res) => {
        try { updated = client.update_card_milestone.end(res); }
        catch (Error e) { updated = null; }
        trimmed_done = true;
    });
    assert(wait_for_condition(() => trimmed_done));
    assert(updated != null);
    assert(updated.milestone_id == "m3");
    assert(transport.last_method == "PATCH");

    bool undated_done = false;
    bool undated_protocol = false;
    client.update_card_milestone.begin(milestone, 10, null, false, null, null, (obj, res) => {
        try { client.update_card_milestone.end(res); }
        catch (Error e) { undated_protocol = (e is HolderLinux.ApiError.PROTOCOL); }
        undated_done = true;
    });
    assert(wait_for_condition(() => undated_done));
    assert(undated_protocol);
}

private void test_suggestion_calls_link_and_place() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"source_id\":\"c1\",\"target_type\":\"card\",\"target_id\":\"c2\",\"kind\":\"ref\",\"created_at\":1}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":[{\"kind\":\"project\",\"id\":\"p1\",\"title\":\"P\"},{\"kind\":\"card\",\"id\":\"c0\",\"title\":\"Notes\"},{\"kind\":\"card\",\"id\":\"c2\",\"title\":\"Garden\"}]}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool linked = false;
    client.link_card_if_absent.begin("p1", "c1", "c2", (obj, res) => {
        try { client.link_card_if_absent.end(res); linked = true; } catch (Error e) { linked = false; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(linked);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/links"));

    done = false;
    Gee.ArrayList<string>? path = null;
    client.card_path_titles.begin("p1", "c2", (obj, res) => {
        try { path = client.card_path_titles.end(res); } catch (Error e) { path = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(path != null && path.size == 2 && path[0] == "Notes" && path[1] == "Garden");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c2/breadcrumbs"));

    done = false;
    bool protocol = false;
    client.card_path_titles.begin("p1", "c2", (obj, res) => {
        try { client.card_path_titles.end(res); } catch (Error e) { protocol = e is HolderLinux.ApiError.PROTOCOL; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(protocol);
}

private void test_card_tags_are_added_and_removed() {
    var card = "{\"ok\":true,\"data\":{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"T\",\"content\":\"#beds\"," +
        "\"tags\":[\"beds\",\"garden/roses\"],\"removable_tags\":[\"garden/roses\"]}}";
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, card);
    transport.enqueue_read(200, card);
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardDetail? tagged = null;
    client.add_card_tag.begin("p1", "c1", "garden/roses", (obj, res) => {
        try { tagged = client.add_card_tag.end(res); } catch (Error e) { tagged = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(tagged != null && ((!) tagged).tags.length == 2);
    assert(((!) tagged).removable_tags.length == 1 && ((!) tagged).removable_tags[0] == "garden/roses");
    assert(transport.last_method == "PUT");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/tags/garden%2Froses"));

    done = false;
    client.remove_card_tag.begin("p1", "c1", "garden/roses", (obj, res) => {
        try { tagged = client.remove_card_tag.end(res); } catch (Error e) { tagged = null; }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(tagged != null);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/tags/garden%2Froses"));
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/api_client_cards/card_tags", test_card_tags_are_added_and_removed);
    Test.add_func("/api_client_cards/suggestion_calls", test_suggestion_calls_link_and_place);

    Test.add_func("/api_client_cards/milestone_body_keeps_other_dates", test_milestone_body_keeps_other_dates);
    Test.add_func("/api_client_cards/list_cards_and_context_and_get_card",
                  test_list_cards_and_context_and_get_card);
    Test.add_func("/api_client_cards/tree_listing_follows_cursor", test_tree_listing_follows_cursor);
    Test.add_func("/api_client_cards/links_create_delete_and_list",
                  test_links_create_delete_and_list);
    Test.add_func("/api_client_cards/create_link_missing_data_and_move_missing_data_are_protocol_errors",
                  test_create_link_missing_data_and_move_missing_data_are_protocol_errors);
    Test.add_func("/api_client_cards/keep_both_card_versions", test_keep_both_card_versions);
    Test.add_func("/api_client_cards/move_card_to_project", test_move_card_to_project);
    Test.add_func("/api_client_cards/merge_text", test_merge_text);
    Test.add_func("/api_client_cards/create_update_position_and_move_card_success",
                  test_create_update_position_and_move_card_success);
    Test.add_func("/api_client_cards/delete_card_sends_delete_to_card_path",
                  test_delete_card_sends_delete_to_card_path);
    Test.add_func("/api_client_cards/project_tags_and_cards_with_tag",
                  test_project_tags_and_cards_with_tag);
    Test.add_func("/api_client_cards/list_link_kinds_reads_the_catalog",
                  test_list_link_kinds_reads_the_catalog);
    Test.add_func("/api_client_cards/card_context_follows_cursor", test_card_context_follows_cursor);
    Test.add_func("/api_client_cards/cards_with_tag_follows_cursor", test_cards_with_tag_follows_cursor);
    Test.add_func("/api_client_cards/count_card_children_counts_every_type_and_page", test_count_card_children_counts_every_type_and_page);
    Test.add_func("/api_client_cards/calendar_and_milestone_endpoints",
                  test_calendar_and_milestone_endpoints);
    Test.add_func("/api_client_cards/tag-assignment", test_tag_assignment_endpoints);
    Test.add_func("/api_client_cards/assignment-history", test_assignment_history_endpoint);
    Test.add_func("/api_client_cards/history-author-evidence", test_history_author_evidence);
    Test.add_func("/api_client_cards/card_history_endpoints",
                  test_card_history_endpoints);
    Test.add_func("/api_client_cards/milestone_endpoints_report_missing_data_and_trim_update_text",
                  test_milestone_endpoints_report_missing_data_and_trim_update_text);

    return Test.run();
}

}
