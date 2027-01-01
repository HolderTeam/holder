using GLib;

namespace HolderLinuxTests {

private HolderLinux.ApiClient make_client(FakeApiHttpTransport transport) {
    return new HolderLinux.ApiClient("http://127.0.0.1:8080", "token-123", transport);
}

private void test_search_cards_sends_query_and_parses_results() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"card_id\":\"c1\",\"title\":\"Card One\",\"updated_at\":11,\"created_at\":10,\"snippet\":\"hello\",\"rank\":1.5}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.SearchCardResult>? results = null;
    client.search_cards.begin("p1", "hello", 25, (obj, res) => {
        try {
            results = client.search_cards.end(res);
        } catch (Error e) {
            results = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(results != null);
    assert(results.size == 1);
    assert(results[0].card_id == "c1");
    assert(results[0].title == "Card One");
    assert(results[0].snippet == "hello");
    assert(transport.last_method == "GET");
    assert(transport.last_uri.contains("/search/cards"));
    assert(transport.last_uri.contains("project_id=p1"));
    assert(transport.last_uri.contains("q=hello"));
    assert(transport.last_uri.contains("limit=25"));
}

private void test_search_cards_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.search_cards.begin("p1", "hello", 30, (obj, res) => {
        try {
            client.search_cards.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_pdf_search_selects_page_matches() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, """{"ok":true,"data":[
        {"resource_id":"res","label":"History","snippet":"É [title] phrase","rank":-0.5,"extraction_id":"alternative",
         "snippet_ranges":[{"start_byte":11,"end_byte":17}],
         "page_match_ranges":[{"start_byte":93,"end_byte":99}],
         "page_text_sha256":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
         "translation_id":"saved-english","attachment_sha256":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
         "pdf_page":{"asset_id":"pdf","filename":"History.pdf","page_number":2}}]}""");
    var client = make_client(transport);
    bool done = false;
    client.search_pdf_pages.begin("project-1", "phrase", (obj, res) => {
        try {
            var results = client.search_pdf_pages.end(res);
            assert(results.size == 1);
            assert(results[0].resource_id == "res");
            assert(results[0].asset_id == "pdf");
            assert(results[0].page_number == 2);
            assert(results[0].extraction_id == "alternative");
            assert(results[0].page_text_sha256 == string.nfill(64, 'a'));
            assert(results[0].translation_id == "saved-english");
            assert(results[0].attachment_sha256 == string.nfill(64, 'b'));
            assert(results[0].snippet == "É [title] phrase");
            var ranges = results[0].snippet_ranges;
            assert(ranges.length == 1);
            assert(ranges[0].start_byte == 11 && ranges[0].end_byte == 17);
            var page_ranges = results[0].page_match_ranges;
            assert(page_ranges.length == 1);
            assert(page_ranges[0].start_byte == 93 && page_ranges[0].end_byte == 99);
            assert(results[0].title == "History.pdf · Page 2 · English");
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.contains("/search/pdf-pages"));
    assert(transport.last_uri.contains("project_id=project-1"));
}

private void test_read_pdf_text_uses_current_asset_revision(string? extraction_id) {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, """{"ok":true,"data":[
        {"source":{"resource_id":"res","asset_id":"pdf","plaintext_sha256":"old"},
         "pages":[{"page_number":1,"text":"Stale text"}]},
        {"extraction_id":"current-extraction","source":{"resource_id":"res","asset_id":"pdf","plaintext_sha256":"current"},
         "pages":[{"page_number":1,"text":""},{"page_number":2,"text":"Résumé"}]},
        {"extraction_id":"alternative","source":{"resource_id":"res","asset_id":"pdf","plaintext_sha256":"current"},
         "pages":[{"page_number":1,"text":"Older alternative"}]}]}""");
    var client = make_client(transport);
    var asset = new HolderLinux.ResourceAsset("pdf", "res", "History.pdf", "application/pdf", 1, "current");
    bool done = false;
    client.read_pdf_text.begin("project-1", asset, extraction_id, (obj, res) => {
        try {
            var saved = client.read_pdf_text.end(res);
            assert(saved != null);
            var pages = saved.pages;
            if (extraction_id == null) {
                assert(saved.extraction_id == "current-extraction");
                assert(pages.length == 2 && pages[0] == "" && pages[1] == "Résumé");
            } else {
                assert(pages.length == 1 && pages[0] == "Older alternative");
            }
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "GET");
    assert(transport.last_uri.contains("/projects/project-1/extractions?asset_id=pdf"));
}

private void test_review_pdf_ocr_sends_language_and_saves_explicitly(bool replace) {
    var transport = new FakeApiHttpTransport();
    var extraction = """{"extraction_id":"saved","source":{"resource_id":"res","asset_id":"pdf","plaintext_sha256":"current"},
        "pages":[{"page_number":1,"text":"Première page"},{"page_number":2,"text":""}]}""";
    var revision = replace ? "\"source-revision\"" : "null";
    transport.enqueue_read(200, """{"ok":true,"data":{"preview_id":"review","base_revision":%s,"result":%s}}"""
        .printf(revision, extraction));
    transport.enqueue_read(201, """{"ok":true,"data":%s}""".printf(extraction));
    var client = make_client(transport);
    var asset = new HolderLinux.ResourceAsset("pdf", "res", "History.pdf", "application/pdf", 1, "current");
    bool done = false;
    client.preview_pdf_ocr.begin("project-1", asset, replace ? "saved" : null, "fra", (obj, res) => {
        try {
            var preview = client.preview_pdf_ocr.end(res);
            assert(transport.last_method == "POST");
            assert(transport.last_uri.contains("/projects/project-1/extractions/preview?"));
            assert(transport.last_uri.contains("resource_id=res"));
            assert(transport.last_uri.contains("asset_id=pdf"));
            assert(transport.last_uri.contains("ocr_language=fra"));
            assert(transport.last_uri.contains("extraction_id=saved") == replace);
            assert(preview.replaces_saved == replace);
            assert(preview.result.pages.length == 2 && preview.result.pages[1] == "");
            client.save_pdf_ocr.begin("project-1", asset, preview, (obj, save_res) => {
                try {
                    var saved = client.save_pdf_ocr.end(save_res);
                    assert(saved.pages[0] == "Première page");
                } catch (Error e) {
                    assert_not_reached();
                }
                done = true;
            });
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/project-1/extractions/preview/review"));
    assert(transport.last_content_type == "application/json");
}

private void test_slow_work_can_outlast_normal_requests() {
    var server = new Soup.Server("server-header", "holder-ocr-preview-test");
    var extraction = """{"extraction_id":"saved",
        "source":{"resource_id":"res","asset_id":"pdf","plaintext_sha256":"current"},
        "pages":[{"page_number":1,"text":"Texte reconnu"}]}""";
    server.add_handler(null, (srv, msg, path, query) => {
        // Not a nested ?:, as some versions of Vala 0.56 free its text too early.
        string body;
        if (path.has_suffix("/run")) {
            body = """{"ok":true,"data":[{
                "assignment_id":"task","project_id":"project-1","project_name":"Home","card_ids":["peas"],
                "tags":["green"],"runner_id":"auto-local","model":"acorn","account":"me","expires_at":1234,
                "max_calls":1,"max_changes":1,"too_long_card_ids":[],"calls":1,"changed":1,"processed":1,"status":"completed","confirmation":""
            }]}""";
        } else if (path.has_suffix("/preview")) {
            body = """{"ok":true,"data":{"preview_id":"review","base_revision":null,"result":%s}}""".printf(extraction);
        } else {
            body = """{"ok":true,"data":[%s]}""".printf(extraction);
        }
        msg.pause();
        Timeout.add(2500, () => {
            msg.set_status(200, null);
            msg.set_response("application/json", Soup.MemoryUse.COPY, (uint8[]) body.data);
            msg.unpause();
            return Source.REMOVE;
        });
    });
    try {
        assert(server.listen(new InetSocketAddress(new InetAddress.from_string("127.0.0.1"), 0),
                             (Soup.ServerListenOptions) 0));
    } catch (Error e) {
        Test.skip(e.message);
        return;
    }
    var base_url = server.get_uris().nth_data(0).to_string();
    if (base_url.has_suffix("/")) base_url = base_url.substring(0, base_url.length - 1);
    var normal = new Soup.Session() { timeout = 1 };
    var client = new HolderLinux.ApiClient(base_url, "token", new HolderLinux.SoupApiHttpTransport(normal));
    var asset = new HolderLinux.ResourceAsset("pdf", "res", "History.pdf", "application/pdf", 1, "current");
    bool normal_timed_out = false;
    HolderLinux.PdfOcrPreview? preview = null;
    HolderLinux.AssignmentPermission? tagged = null;
    var grant = new HolderLinux.AssignmentPermission() { assignment_id = "task", project_id = "project-1", confirmation = "yes" };
    client.run_assignment.begin(grant, (obj, result) => {
        try {
            tagged = client.run_assignment.end(result);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    client.read_pdf_text.begin("project-1", asset, null, (obj, result) => {
        try {
            client.read_pdf_text.end(result);
            assert_not_reached();
        } catch (Error e) {
            assert(e is HolderLinux.ApiError.TRANSPORT && "timed out" in e.message);
            normal_timed_out = true;
        }
    });
    client.preview_pdf_ocr.begin("project-1", asset, null, "fra", (obj, result) => {
        try {
            preview = client.preview_pdf_ocr.end(result);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => normal_timed_out && preview != null && tagged != null, 6000));
    assert(preview.preview_id == "review" && preview.result.pages[0] == "Texte reconnu");
    assert(tagged.status == "completed");
    server.disconnect();
}

private async void exercise_pdf_translation(FakeApiHttpTransport transport) throws Error {
    var preview = """{"source":{"resource_id":"extraction","revision_oid":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"},
        "target_language":"en","pages":[{"source_page_number":1,"text":""},{"source_page_number":2,"text":"The text"}],
        "provenance":{"processor":"ctranslate2","processor_version":"1","source_language":"fr"}}""";
    var saved = preview.substring(0, preview.length - 1) + ""","resource_id":"saved","project_id":"project"}""";
    transport.enqueue_read(202, """{"ok":true,"data":{"job_id":"job","status":"queued"}}""");
    transport.enqueue_read(200, """{"ok":true,"data":{"job_id":"job","status":"completed","result":%s}}""".printf(preview));
    transport.enqueue_read(201, """{"ok":true,"data":%s}""".printf(saved));
    transport.enqueue_read(200, """{"ok":true,"data":[
        {"resource_id":"saved","label":"Reviewed copy","created_at":1710000000,"automatic":false,"source_is_current":true},
        {"resource_id":"older","label":"Older copy","created_at":1700000000,"automatic":true,"source_is_current":false},
        {"resource_id":"offline","label":"Offline copy","created_at":0,"automatic":false,"source_is_current":null},
        {"resource_id":"id-only"}
    ]}""");
    transport.enqueue_read(200, """{"ok":true,"data":%s}""".printf(saved));
    transport.enqueue_read(200, """{"ok":true,"data":{
        "resource_id":"saved-fr","project_id":"project",
        "source":{"resource_id":"extraction","revision_oid":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"},
        "target_language":"fr","pages":[{"source_page_number":1,"text":"Texte traduit"}],
        "provenance":{"processor":"ctranslate2","processor_version":"1","source_language":"en"}
    }}""");
    var client = make_client(transport);

    var queued = yield client.start_pdf_translation("project", "extraction", null);
    assert(queued.status == "queued" && queued.result == null && transport.last_method == "POST");
    assert(transport.last_uri.contains("/projects/project/translation-previews"));
    assert(transport.last_content_type == "application/json");
    var completed = yield client.get_pdf_translation_job("project", "extraction", queued.job_id);
    assert(completed.result != null && completed.result.pages[0] == "" && completed.result.pages[1] == "The text");
    assert(transport.last_uri.has_suffix("/translation-previews/job"));
    var translation = yield client.save_pdf_translation("project", "extraction", completed.result);
    assert(translation.resource_id == "saved" && transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/translations") && transport.last_content_type == "application/json");
    var references = yield client.list_pdf_translations("project", "extraction");
    assert(references.size == 4 && references[0].resource_id == "saved" && references[0].label == "Reviewed copy");
    assert(references[0].created_at == 1710000000 && references[0].automatic == false &&
        references[0].source_is_current == true);
    assert(references[1].automatic == true && references[1].source_is_current == false);
    assert(references[2].created_at == 0 && references[2].source_is_current == null);
    assert(references[3].resource_id == "id-only" && references[3].label == null &&
        references[3].created_at == null && references[3].automatic == null && references[3].source_is_current == null);
    assert(transport.last_uri.contains("extraction_id=extraction"));
    assert(transport.last_uri.contains("target_language=en"));
    var reopened = yield client.read_pdf_translation("project", "extraction", references[0].resource_id);
    assert(reopened.pages[1] == "The text" && transport.last_uri.has_suffix("/translations/saved"));
    var french = yield client.read_pdf_translation("project", "extraction", "saved-fr");
    assert(french.resource_id == "saved-fr" && french.pages[0] == "Texte traduit");
    assert(french.payload.get_string_member("target_language") == "fr");
    assert(transport.last_uri.has_suffix("/translations/saved-fr"));
}

private void test_pdf_translation_transport() {
    bool done = false;
    exercise_pdf_translation.begin(new FakeApiHttpTransport(), (obj, result) => {
        try {
            exercise_pdf_translation.end(result);
        } catch (Error e) {
            assert_not_reached();
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
}

private const string SUGGESTIONS_JSON = "{\"ok\":true,\"data\":{\"language\":\"en\",\"version\":1,\"live_cards\":3,\"counted_cards\":3,\"complete\":true,"
    + "\"tags\":[{\"tag\":\"garden/roses\",\"found_by\":\"vocabulary\",\"exact\":true,\"score\":0.5,\"title\":[],\"body\":[{\"start\":4,\"end\":9}],"
    + "\"similar_cards\":[{\"card_id\":\"c3\",\"title\":\"Roses\"},{\"card_id\":\"c4\",\"title\":\"Beds\"}]}],"
    + "\"links\":[{\"card\":{\"card_id\":\"c2\",\"title\":\"Quartz Garden\",\"created_at\":5,\"updated_at\":6,\"deleted_at\":null},"
    + "\"ambiguous\":true,\"found_by\":\"vocabulary\",\"exact\":true,\"score\":0.4,\"title\":[{\"start\":0,\"end\":6}],\"body\":[]}]}}";

private HolderLinux.CardSuggestions? suggest(string body, out bool failed) {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, body);
    var client = make_client(transport);
    bool done = false;
    bool error = false;
    HolderLinux.CardSuggestions? found = null;
    client.suggest_card_connections.begin("p1", "c1", null, 5, (obj, res) => {
        try {
            found = client.suggest_card_connections.end(res);
        } catch (Error e) {
            error = e is HolderLinux.ApiError.PARSE;
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/search/card-connections"));
    failed = error;
    return found;
}

private void test_suggest_card_connections_parses_tags_and_links() {
    bool failed;
    var found = suggest(SUGGESTIONS_JSON, out failed);
    assert(!failed && found != null);
    assert(found.complete);
    assert(found.tags.size == 1);
    assert(found.tags[0].tag == "garden/roses");
    assert(found.tags[0].similar_cards == 2);
    assert(found.tags[0].title.length == 0);
    assert(found.tags[0].body.length == 1 && found.tags[0].body[0].start_byte == 4 && found.tags[0].body[0].end_byte == 9);
    assert(found.links.size == 1);
    var link = found.links[0];
    assert(link.card.card_id == "c2" && link.card.project_id == "p1" && link.card.title == "Quartz Garden");
    assert(link.card.updated_at == 6);
    assert(link.ambiguous);
    assert(link.title.length == 1 && link.title[0].end_byte == 6);
}

private void test_suggest_card_connections_rejects_unreadable_answers() {
    string[] bodies = {
        "{\"ok\":true}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[1],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[{\"tag\":\"\",\"title\":[],\"body\":[]}],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[{\"tag\":\"a\",\"body\":[]}],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[{\"tag\":\"a\",\"title\":[2],\"body\":[]}],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[{\"tag\":\"a\",\"title\":[{\"start\":3,\"end\":3}],\"body\":[]}],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[{\"tag\":\"a\",\"title\":[],\"body\":[]}],\"links\":[]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[],\"links\":[{\"title\":[],\"body\":[]}]}}",
        "{\"ok\":true,\"data\":{\"complete\":true,\"tags\":[],\"links\":[{\"card\":{\"title\":\"x\"},\"title\":[],\"body\":[]}]}}",
    };
    foreach (var body in bodies) {
        bool failed;
        var found = suggest(body, out failed);
        if (!failed || found != null) {
            stderr.printf("accepted: %s\n", body);
        }
        assert(failed && found == null);
    }
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/api_client_search/suggest_card_connections", test_suggest_card_connections_parses_tags_and_links);
    Test.add_func("/api_client_search/suggest_card_connections_unreadable", test_suggest_card_connections_rejects_unreadable_answers);

    Test.add_func("/api_client_search/search_cards_sends_query_and_parses_results",
                  test_search_cards_sends_query_and_parses_results);
    Test.add_func("/api_client_search/search_cards_missing_data_is_protocol_error",
                  test_search_cards_missing_data_is_protocol_error);
    Test.add_func("/api_client_search/pdf_page_matches", test_pdf_search_selects_page_matches);

    Test.add_func("/api_client_search/read_pdf_text", () => test_read_pdf_text_uses_current_asset_revision(null));
    Test.add_func("/api_client_search/review_pdf_ocr_replace", () => test_review_pdf_ocr_sends_language_and_saves_explicitly(true));
    Test.add_func("/api_client_search/review_pdf_ocr_create", () => test_review_pdf_ocr_sends_language_and_saves_explicitly(false));
    Test.add_func("/api_client_search/slow_work_can_outlast_normal_requests", test_slow_work_can_outlast_normal_requests);
    Test.add_func("/api_client_search/pdf_translation_transport", test_pdf_translation_transport);
    Test.add_func("/api_client_search/read_matching_extraction",
                  () => test_read_pdf_text_uses_current_asset_revision("alternative"));
    return Test.run();
}

}
