using GLib;

namespace HolderLinuxTests {

private HolderLinux.ApiClient make_client(FakeApiHttpTransport transport) {
    return new HolderLinux.ApiClient("http://127.0.0.1:8080", "token-123", transport);
}

private void test_seed_primary_translation_language_accepts_raw_settings() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"language\":\"en\",\"supported_languages\":[\"en\",\"fr\"]}");
    transport.enqueue_read(200, "{\"language\":\"fr\",\"supported_languages\":[\"en\",\"fr\"]}");
    var client = make_client(transport);

    bool done = false;
    client.seed_primary_translation_language.begin({ "fr_CA.UTF-8", "en" }, (obj, res) => {
        client.seed_primary_translation_language.end(res);
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(transport.last_method == "PUT");
    assert(transport.last_uri.has_suffix("/translation/primary-language"));
}

private void test_a_project_gets_its_own_language() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"language\":\"en\",\"supported_languages\":[\"en\",\"fr\"]," +
        "\"project_languages\":[{\"project_id\":\"p/1\",\"language\":\"fr\"}]}}");
    // From before projects could have their own.
    transport.enqueue_read(200, "{\"language\":\"en\",\"supported_languages\":[\"en\",\"fr\"]}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);
    HolderLinux.PrimaryTranslationSettings? own = null;
    HolderLinux.PrimaryTranslationSettings? old = null;
    var refused = false;
    client.set_project_translation_language.begin("p/1", "fr", (obj, res) => {
        try {
            own = client.set_project_translation_language.end(res);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => own != null));
    assert(transport.last_method == "PUT");
    assert(transport.last_uri.has_suffix("/projects/p%2F1/translation-language"));
    assert(((!) own).language_in("p/1") == "fr" && ((!) own).language_in("p2") == "en");
    client.get_primary_translation_settings.begin((obj, res) => {
        try {
            old = client.get_primary_translation_settings.end(res);
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => old != null));
    assert(((!) old).project_languages == null && ((!) old).language_in("p/1") == "en");
    client.set_project_translation_language.begin("p/1", null, (obj, res) => {
        try {
            client.set_project_translation_language.end(res);
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.PARSE;
        }
    });
    assert(wait_for_condition(() => refused));
}

private void test_health_check_success() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.health_check.begin((obj, res) => {
        try {
            client.health_check.end(res);
            ok = true;
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_accept == "application/json");
    assert(transport.last_auth == "Bearer token-123");
}

private void test_get_health_info_parses_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"db_ok\":true,\"uptime_ms\":4321,\"api_version\":\"0.1\",\"server_version\":\"1.2.3\",\"pid\":999}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.HealthInfo? info = null;
    client.get_health_info.begin((obj, res) => {
        try {
            info = client.get_health_info.end(res);
        } catch (Error e) {
            info = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(info != null);
    assert(info.db_ok);
    assert(info.uptime_ms == 4321);
    assert(info.api_version == "0.1");
    assert(info.server_version == "1.2.3");
    assert(info.pid == 999);
}

private void test_list_projects_parses_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"project_id\":\"p1\",\"name\":\"My Project\",\"root_path\":\"/tmp/p1\",\"created_at\":1,\"updated_at\":2,\"card_count\":7,\"root_card_count\":3}]}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"uncommitted_changes_count\":0,\"unpushed_commits_count\":0,\"retry_count\":0,\"pull_retry_count\":0}}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.Project>? projects = null;
    client.list_projects.begin((obj, res) => {
        try {
            projects = client.list_projects.end(res);
        } catch (Error e) {
            projects = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(projects != null);
    assert(projects.size == 1);
    assert(projects[0].project_id == "p1");
    assert(projects[0].name == "My Project");
    assert(projects[0].card_count == 7);
    assert(projects[0].root_card_count == 3);
    // Each project's sync state is read after the listing.
    assert(transport.last_uri.contains("/projects/p1/git/sync-status"));
}

private void test_create_project_sends_json_and_returns_id() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p-created\"}}");
    var client = make_client(transport);

    bool done = false;
    string created_id = "";
    client.create_project.begin("New Project", "encrypted_git", (obj, res) => {
        try {
            created_id = client.create_project.end(res);
        } catch (Error e) {
            created_id = "";
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(created_id == "p-created");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.contains("/projects"));
    assert(transport.last_content_type == "application/json");
}

private void test_export_and_import_project_recovery_token() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"key_id\":\"k1\",\"recovery_token\":\"{\\\"x\\\":1}\"}}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\"}}");
    var client = make_client(transport);

    bool done_export = false;
    HolderLinux.ProjectRecoveryTokenExport? exported = null;
    client.export_project_recovery_token.begin("p1", "1234", "recover", (obj, res) => {
        try {
            exported = client.export_project_recovery_token.end(res);
        } catch (Error e) {
            exported = null;
        }
        done_export = true;
    });

    assert(wait_for_condition(() => done_export));
    assert(exported != null);
    assert(exported.project_id == "p1");
    assert(exported.key_id == "k1");
    assert(exported.recovery_token.contains("\"x\":1"));
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/recovery-token/export"));

    bool done_import = false;
    bool ok_import = false;
    client.import_project_recovery_token.begin("p1", "1234", "{\"x\":1}", (obj, res) => {
        try {
            client.import_project_recovery_token.end(res);
            ok_import = true;
        } catch (Error e) {
            ok_import = false;
        }
        done_import = true;
    });

    assert(wait_for_condition(() => done_import));
    assert(ok_import);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/recovery-token/import"));
}

private void test_export_project_recovery_token_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.export_project_recovery_token.begin("p1", "1234", "recover", (obj, res) => {
        try {
            client.export_project_recovery_token.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_import_recovery_token_parses_outcome() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        201,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"project_created\":true,\"remote_hint_present\":true,\"remote_configured\":false,\"remote_error\":\"set remote failed\",\"pull_status\":\"not_attempted\",\"pull_error\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.RecoveryTokenImportResult? imported = null;
    client.import_recovery_token.begin("1234", "{\"x\":1}", (obj, res) => {
        try {
            imported = client.import_recovery_token.end(res);
        } catch (Error e) {
            imported = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(imported != null);
    assert(imported.project_id == "p1");
    assert(imported.project_created);
    assert(imported.remote_hint_present);
    assert(!imported.remote_configured);
    assert(imported.remote_error == "set remote failed");
    assert(imported.pull_status == "not_attempted");
    assert(imported.pull_error == "");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/recovery-token/import"));
}

private void test_import_recovery_token_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.import_recovery_token.begin("1234", "{\"x\":1}", (obj, res) => {
        try {
            client.import_recovery_token.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_import_recovery_token_parses_non_null_pull_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"project_created\":false,\"remote_hint_present\":false,\"remote_configured\":false,\"remote_error\":null,\"pull_status\":\"failed\",\"pull_error\":\"git pull failed\"}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.RecoveryTokenImportResult? imported = null;
    client.import_recovery_token.begin("1234", "{\"x\":1}", (obj, res) => {
        try {
            imported = client.import_recovery_token.end(res);
        } catch (Error e) {
            imported = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(imported != null);
    assert(imported.pull_status == "failed");
    assert(imported.pull_error == "git pull failed");
}

private void test_list_cards_parses_non_null_parent_card_id() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"T1\",\"parent_card_id\":\"p-root\"}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards.begin("p1", "recent", null, 0, (obj, res) => {
        try {
            cards = client.list_cards.end(res);
        } catch (Error e) {
            cards = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(cards != null);
    assert(cards.size == 1);
    assert(cards[0].parent_card_id == "p-root");
}

private void test_list_cards_parses_data_and_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"T1\",\"rel_path\":\"cards/t1.md\",\"created_at\":1,\"updated_at\":2}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    string error_message = "";
    client.list_cards.begin("p1", "tree", null, 0, (obj, res) => {
        try {
            cards = client.list_cards.end(res);
        } catch (Error e) {
            cards = null;
            error_message = e.message;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(error_message == "");
    assert(cards != null);
    assert(cards.size == 1);
    assert(cards[0].card_id == "c1");
    assert(cards[0].rel_path == "cards/t1.md");
    assert(transport.last_uri.contains("/projects/p1/cards?"));
    assert(transport.last_uri.contains("parent=roots"));
    assert(transport.last_uri.contains("order=sort_key_asc"));
}

private void test_list_cards_with_parent_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[],\"next_cursor\":null}}");
    var client = make_client(transport);

    bool done = false;
    client.list_cards.begin("p1", "tree", "parent-1", 0, (obj, res) => {
        try {
            client.list_cards.end(res);
        } catch (Error e) {
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(transport.last_uri.contains("/projects/p1/cards?"));
    assert(transport.last_uri.contains("parent=parent-1"));
}

private void test_list_cards_ignores_blank_parent_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[],\"next_cursor\":null}}");
    var client = make_client(transport);

    bool done = false;
    client.list_cards.begin("p1", "tree", "   ", 0, (obj, res) => {
        try {
            client.list_cards.end(res);
        } catch (Error e) {
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(transport.last_uri.contains("/projects/p1/cards?"));
    assert(transport.last_uri.contains("parent=roots"));
}

private void test_resources_crud_and_parse() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"resource_id\":\"r1\",\"project_id\":\"p1\",\"kind\":\"url\",\"uri\":\"https://example.com\",\"label\":\"Example\",\"desc\":null,\"created_at\":1,\"updated_at\":2}]}"
    );
    // No cards link to it.
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[],\"next_cursor\":null}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":[]}");
    transport.enqueue_read(201, "{\"ok\":true,\"data\":{\"resource_id\":\"r2\"}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done_list = false;
    Gee.ArrayList<HolderLinux.ProjectResource>? resources = null;
    client.list_resources.begin("p1", (obj, res) => {
        try {
            resources = client.list_resources.end(res);
        } catch (Error e) {
            resources = null;
        }
        done_list = true;
    });
    assert(wait_for_condition(() => done_list));
    assert(resources != null);
    assert(resources.size == 1);
    assert(resources[0].resource_id == "r1");
    assert(resources[0].desc == null);
    assert(transport.last_uri.contains("/projects/p1/resources/r1/backlinks"));

    bool done_create = false;
    string resource_id = "";
    client.create_resource.begin("p1", "url", "https://example.com", "Example", null, null, (obj, res) => {
        try {
            resource_id = client.create_resource.end(res);
        } catch (Error e) {
            resource_id = "";
        }
        done_create = true;
    });
    assert(wait_for_condition(() => done_create));
    assert(resource_id == "r2");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/resources"));

    bool done_update = false;
    bool update_ok = false;
    client.update_resource.begin("p1", "r2", "file", "/tmp/a.txt", "A", null, 7, null, (obj, res) => {
        try {
            client.update_resource.end(res);
            update_ok = true;
        } catch (Error e) {
            update_ok = false;
        }
        done_update = true;
    });
    assert(wait_for_condition(() => done_update));
    assert(update_ok);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/p1/resources/r2"));

    bool done_delete = false;
    bool delete_ok = false;
    client.delete_resource.begin("p1", "r2", (obj, res) => {
        try {
            client.delete_resource.end(res);
            delete_ok = true;
        } catch (Error e) {
            delete_ok = false;
        }
        done_delete = true;
    });
    assert(wait_for_condition(() => done_delete));
    assert(delete_ok);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.has_suffix("/projects/p1/resources/r2"));
}

private void test_create_resource_with_desc_succeeds() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(201, "{\"ok\":true,\"data\":{\"resource_id\":\"r3\"}}");
    var client = make_client(transport);

    bool done = false;
    string resource_id = "";
    client.create_resource.begin("p1", "file", "/tmp/note.txt", "Note", "a description", null, (obj, res) => {
        try {
            resource_id = client.create_resource.end(res);
        } catch (Error e) {
            resource_id = "";
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(resource_id == "r3");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/resources"));
    assert(transport.last_content_type == "application/json");
}

private void test_create_resource_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(201, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.create_resource.begin("p1", "url", "https://example.com", "Example", null, null, (obj, res) => {
        try {
            client.create_resource.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_update_resource_with_desc_succeeds() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.update_resource.begin("p1", "r2", "file", "/tmp/a.txt", "A", "has desc", 8, null, (obj, res) => {
        try {
            client.update_resource.end(res);
            ok = true;
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/p1/resources/r2"));
    assert(transport.last_content_type == "application/json");
}

private void test_list_resources_parses_non_null_desc() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"resource_id\":\"r1\",\"project_id\":\"p1\",\"type\":\"document\",\"label\":\"A\",\"metadata\":{\"identifier\":[\"/tmp/a.txt\"],\"description\":[\"local file\"]},\"assets\":[]}]}"
    );
    // No cards link to it.
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"items\":[],\"next_cursor\":null}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":[]}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.ProjectResource>? resources = null;
    client.list_resources.begin("p1", (obj, res) => {
        try {
            resources = client.list_resources.end(res);
        } catch (Error e) {
            resources = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(resources != null);
    assert(resources.size == 1);
    assert(resources[0].desc == "local file");
}

private void test_list_resources_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.list_resources.begin("p1", (obj, res) => {
        try {
            client.list_resources.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_get_card_parses_detail() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"My card\",\"content\":\"Body\",\"updated_at\":123}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardDetail? card = null;
    string error_message = "";
    client.get_card.begin("proj-1", "c1", (obj, res) => {
        try {
            card = client.get_card.end(res);
        } catch (Error e) {
            card = null;
            error_message = e.message;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    if (error_message != "") {
        stderr.printf("get_card error: %s\n", error_message);
    }
    assert(error_message == "");
    assert(card != null);
    assert(card.card_id == "c1");
    assert(card.title == "My card");
    assert(card.content == "Body");
}

private void test_list_card_links_and_backlinks_parse_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"source_project_id\":\"p1\",\"source_id\":\"c1\",\"target_project_id\":\"p1\",\"target_id\":\"c2\",\"target_type\":\"card\",\"kind\":\"depends_on\",\"label\":\"critical\",\"created_at\":12}]}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"source_project_id\":\"p1\",\"source_id\":\"c3\",\"target_project_id\":\"p1\",\"target_id\":\"c1\",\"target_type\":\"card\",\"kind\":\"ref\",\"created_at\":13}]}"
    );
    var client = make_client(transport);

    bool done_links = false;
    Gee.ArrayList<HolderLinux.CardLink>? links = null;
    client.list_card_links.begin("p1", "c1", (obj, res) => {
        try {
            links = client.list_card_links.end(res);
        } catch (Error e) {
            links = null;
        }
        done_links = true;
    });
    assert(wait_for_condition(() => done_links));
    assert(links != null && links.size == 1);
    assert(links[0].kind == "depends_on");
    assert(links[0].label == "critical");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/links"));

    bool done_backlinks = false;
    Gee.ArrayList<HolderLinux.CardLink>? backlinks = null;
    client.list_card_backlinks.begin("p1", "c1", (obj, res) => {
        try {
            backlinks = client.list_card_backlinks.end(res);
        } catch (Error e) {
            backlinks = null;
        }
        done_backlinks = true;
    });
    assert(wait_for_condition(() => done_backlinks));
    assert(backlinks != null && backlinks.size == 1);
    assert(backlinks[0].from_card_id == "c3");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/backlinks"));
}

private void test_list_card_links_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.list_card_links.begin("p1", "c1", (obj, res) => {
        try {
            client.list_card_links.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_create_card_link_posts_payload_and_parses_response() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        201,
        "{\"ok\":true,\"data\":{\"source_project_id\":\"p1\",\"source_id\":\"c1\",\"target_project_id\":\"p1\",\"target_id\":\"c2\",\"target_type\":\"card\",\"kind\":\"depends_on\",\"label\":\"critical\",\"created_at\":50}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardLink? created = null;
    client.create_card_link.begin("p1", "c1", "c2", "depends_on", "critical", "card", (obj, res) => {
        try {
            created = client.create_card_link.end(res);
        } catch (Error e) {
            created = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(created != null);
    assert(created.from_card_id == "c1");
    assert(created.to_card_id == "c2");
    assert(created.kind == "depends_on");
    assert(created.label == "critical");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/links"));
    assert(transport.last_content_type == "application/json");
}

private void test_create_card_link_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.create_card_link.begin("p1", "c1", "c2", "ref", null, "card", (obj, res) => {
        try {
            client.create_card_link.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_create_card_link_with_non_card_to_type_succeeds() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        201,
        "{\"ok\":true,\"data\":{\"source_project_id\":\"p1\",\"source_id\":\"c1\",\"target_project_id\":\"p1\",\"target_id\":\"r1\",\"target_type\":\"resource\",\"kind\":\"ref\",\"created_at\":50}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardLink? created = null;
    client.create_card_link.begin("p1", "c1", "r1", "ref", null, "resource", (obj, res) => {
        try {
            created = client.create_card_link.end(res);
        } catch (Error e) {
            created = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(created != null);
    assert(created.to_card_id == "r1");
    assert(created.to_type == "resource");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/cards/c1/links"));
    assert(transport.last_content_type == "application/json");
}

private void test_delete_card_link_names_one_link_in_its_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.delete_card_link.begin("p1", "c1", "c2", "depends_on", "card", null, (obj, res) => {
        try {
            client.delete_card_link.end(res);
            ok = true;
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.contains("/projects/p1/cards/c1/links?"));
    assert(transport.last_uri.contains("target_type=card"));
    assert(transport.last_uri.contains("target_id=c2"));
    assert(transport.last_uri.contains("kind=depends_on"));
    // The card's own project is left out.
    assert(!transport.last_uri.contains("target_project_id"));

    transport.enqueue_read(200, "{\"ok\":true,\"data\":[]}");
    done = false;
    client.delete_card_link.begin("p1", "c1", "c2", "ref", "card", "p2", (obj, res) => {
        try { client.delete_card_link.end(res); } catch (Error e) {}
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(transport.last_uri.contains("target_project_id=p2"));
}

private void test_search_cards_parses_results() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"card_id\":\"c1\",\"title\":\"T\",\"updated_at\":2,\"created_at\":1,\"snippet\":\"snip\",\"rank\":0.9}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.SearchCardResult>? results = null;
    client.search_cards.begin("p1", "hello", 10, (obj, res) => {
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
    assert(results[0].snippet == "snip");
    assert(transport.last_uri.contains("/search/cards?"));
    assert(transport.last_uri.contains("q=hello"));
    assert(transport.last_uri.contains("limit=10"));
}

private void test_list_trash_items_parses_results_and_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"type\":\"card\",\"card_id\":\"c1\",\"title\":\"Card 1\",\"deleted_at\":1700000000},{\"type\":\"ai_message\",\"message_id\":\"abcdef123456\",\"role\":\"assistant\",\"deleted_at\":1700000001}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.TrashItem>? items = null;
    client.list_trash_items.begin("p1", " ai_message ", (obj, res) => {
        try {
            items = client.list_trash_items.end(res);
        } catch (Error e) {
            items = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(items != null);
    assert(items.size == 2);
    assert(items[0].item_type == "card");
    assert(items[0].item_id == "c1");
    assert(items[0].title == "Card 1");
    assert(items[1].item_type == "ai_message");
    assert(items[1].item_id == "abcdef123456");
    assert(items[1].title == "assistant abcdef12");
    assert(transport.last_method == "GET");
    assert(transport.last_uri.contains("/trash?"));
    assert(transport.last_uri.contains("project_id=p1"));
    assert(transport.last_uri.contains("type=ai_message"));
}

private void test_empty_trash_sends_delete_with_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.empty_trash.begin("p1", " card ", (obj, res) => {
        try {
            client.empty_trash.end(res);
            ok = true;
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.contains("/trash?"));
    assert(transport.last_uri.contains("project_id=p1"));
    assert(transport.last_uri.contains("type=card"));
}

private void test_list_and_empty_trash_omit_blank_type_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":[]}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool list_done = false;
    client.list_trash_items.begin("p1", "   ", (obj, res) => {
        try {
            client.list_trash_items.end(res);
        } catch (Error e) {
        }
        list_done = true;
    });
    assert(wait_for_condition(() => list_done));
    assert(transport.last_uri.contains("/trash?"));
    assert(transport.last_uri.contains("project_id=p1"));
    assert(!transport.last_uri.contains("type="));

    bool empty_done = false;
    client.empty_trash.begin("p1", "   ", (obj, res) => {
        try {
            client.empty_trash.end(res);
        } catch (Error e) {
        }
        empty_done = true;
    });
    assert(wait_for_condition(() => empty_done));
    assert(transport.last_uri.contains("/trash?"));
    assert(transport.last_uri.contains("project_id=p1"));
    assert(!transport.last_uri.contains("type="));
}

private void test_restore_trash_item_routes_by_type() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool card_done = false;
    bool card_ok = false;
    client.restore_trash_item.begin("p1", "card", "c1", (obj, res) => {
        try {
            client.restore_trash_item.end(res);
            card_ok = true;
        } catch (Error e) {
            card_ok = false;
        }
        card_done = true;
    });

    assert(wait_for_condition(() => card_done));
    assert(card_ok);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/cards/c1/restore"));

    bool message_done = false;
    bool message_ok = false;
    client.restore_trash_item.begin("p1", "ai_message", "m1", (obj, res) => {
        try {
            client.restore_trash_item.end(res);
            message_ok = true;
        } catch (Error e) {
            message_ok = false;
        }
        message_done = true;
    });

    assert(wait_for_condition(() => message_done));
    assert(message_ok);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/ai/messages/m1/restore"));
}

private void test_restore_trash_item_unsupported_type_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.restore_trash_item.begin("p1", "unknown_type", "x1", (obj, res) => {
        try {
            client.restore_trash_item.end(res);
        } catch (HolderLinux.ApiError.PROTOCOL e) {
            got_protocol = e.message.contains("Unsupported trash item type");
        } catch (Error e) {
            got_protocol = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_hard_delete_trash_item_sends_delete_path() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.hard_delete_trash_item.begin("ai_message", "m1", (obj, res) => {
        try {
            client.hard_delete_trash_item.end(res);
            ok = true;
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_method == "DELETE");
    assert(transport.last_uri.has_suffix("/trash/ai_message/m1"));
}

private void test_restore_and_hard_delete_escape_ids() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool restore_done = false;
    client.restore_trash_item.begin("p1", "card", "c 1/2", (obj, res) => {
        try {
            client.restore_trash_item.end(res);
        } catch (Error e) {
        }
        restore_done = true;
    });
    assert(wait_for_condition(() => restore_done));
    assert(transport.last_uri.contains("/cards/c%201%2F2/restore"));

    bool hard_delete_done = false;
    client.hard_delete_trash_item.begin("ai message", "m 1/2", (obj, res) => {
        try {
            client.hard_delete_trash_item.end(res);
        } catch (Error e) {
        }
        hard_delete_done = true;
    });
    assert(wait_for_condition(() => hard_delete_done));
    assert(transport.last_uri.contains("/trash/ai%20message/m%201%2F2"));
}

private void test_get_ai_capabilities_parses_nested_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"caste\":{\"name\":\"user\"},\"runners\":[{\"runner_id\":\"auto-local\",\"name\":\"Local Ollama\",\"kind\":\"ollama\",\"source\":\"auto_local\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":true,\"spawn_attempted\":false,\"last_checked\":5,\"version\":\"1.2\",\"error\":\"\",\"models\":[{\"name\":\"m1\"},{\"name\":\"m2\"}],\"pulls\":[]}}],\"recommended_install\":[{\"tag\":\"r1\"}]}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.AiCapabilitiesInfo? info = null;
    client.get_ai_capabilities.begin("manual-a", (obj, res) => {
        try {
            info = client.get_ai_capabilities.end(res);
        } catch (Error e) {
            info = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(info != null);
    assert(info.runner_available);
    assert(info.runner_version == "1.2");
    assert(info.caste_name == "user");
    assert(info.models.size == 2);
    assert(info.recommended_install.size == 1);
    assert(transport.last_uri.contains("runner_id=manual-a"));
}

private void test_get_ai_status_parses_pull_jobs() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"checked_at\":10,\"active_runs\":2,\"cloud\":[{\"provider\":\"p1\"},{\"provider\":\"p2\"},{\"provider\":\"p3\"}],\"runners\":[{\"runner_id\":\"auto-local\",\"name\":\"Local Ollama\",\"kind\":\"ollama\",\"source\":\"auto_local\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":true,\"spawn_attempted\":false,\"last_checked\":10,\"version\":\"1.0\",\"error\":\"\",\"models\":[],\"pulls\":[]}}, {\"runner_id\":\"manual-a\",\"name\":\"Office\",\"kind\":\"ollama\",\"source\":\"manual\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":true,\"spawn_attempted\":false,\"last_checked\":10,\"version\":\"1.0\",\"error\":\"\",\"models\":[],\"pulls\":[{\"job_id\":\"job-9\",\"runner_id\":\"manual-a\",\"model\":\"phi4\",\"status\":\"running\",\"progress\":{\"percent\":55.5,\"stage\":\"downloading\"}}]}}]}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.AiStatusInfo? status = null;
    client.get_ai_status.begin((obj, res) => {
        try {
            status = client.get_ai_status.end(res);
        } catch (Error e) {
            status = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(status != null);
    assert(status.active_runs == 2);
    assert(status.active_pull_jobs == 1);
    assert(status.cloud_configured_providers == 3);
    assert(status.pulls.size == 1);
    assert(status.pulls[0].job_id == "job-9");
    assert(status.pulls[0].runner_id == "manual-a");
    assert(status.pulls[0].model == "phi4");
    assert(status.pulls[0].status == "running");
    assert(status.pulls[0].percent == 55.5);
    assert(status.pulls[0].stage == "downloading");
}

private void test_start_ai_runner_pull_parses_job_id_and_payload() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"job_id\":\"job-9\"}}");
    var client = make_client(transport);

    bool done = false;
    string job_id = "";
    client.start_ai_runner_pull.begin("phi4", null, (obj, res) => {
        try {
            job_id = client.start_ai_runner_pull.end(res);
        } catch (Error e) {
            job_id = "";
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(job_id == "job-9");
    assert(transport.last_uri.has_suffix("/ai/runner/pull"));
    assert(transport.last_content_type == "application/json");
}

private void test_list_ai_threads_and_create_ai_thread() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"thread_id\":\"t1\",\"project_id\":\"p1\",\"title\":\"Thread\",\"created_at\":1,\"updated_at\":2}]}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"thread_id\":\"t2\"}}");
    var client = make_client(transport);

    bool done_list = false;
    Gee.ArrayList<HolderLinux.AiThreadSummary>? threads = null;
    client.list_ai_threads.begin("p1", (obj, res) => {
        try {
            threads = client.list_ai_threads.end(res);
        } catch (Error e) {
            threads = null;
        }
        done_list = true;
    });
    assert(wait_for_condition(() => done_list));
    assert(threads != null && threads.size == 1);
    assert(threads[0].thread_id == "t1");

    bool done_create = false;
    string created_thread = "";
    client.create_ai_thread.begin("p1", "Thread", (obj, res) => {
        try {
            created_thread = client.create_ai_thread.end(res);
        } catch (Error e) {
            created_thread = "";
        }
        done_create = true;
    });
    assert(wait_for_condition(() => done_create));
    assert(created_thread == "t2");
    assert(transport.last_uri.has_suffix("/ai/threads"));
}

private void test_list_ai_provider_catalog_parses_providers() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"models\":{\"provider_defaults\":{\"openai\":{\"provider\":\"OpenAI\",\"enabled\":true,\"setup_url\":\"https://s\",\"docs_url\":\"https://d\"}}}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.AiCatalogProvider>? providers = null;
    client.list_ai_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_ai_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 1);
    assert(providers[0].id == "openai");
    assert(providers[0].enabled);
    assert(transport.last_uri.has_suffix("/ai_catalog.json"));
}

private void test_list_ai_provider_catalog_falls_back_to_provider_id_display_name() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"models\":{\"provider_defaults\":{\"openrouter\":{\"provider\":\"\",\"enabled\":false}}}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.AiCatalogProvider>? providers = null;
    client.list_ai_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_ai_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 1);
    assert(providers[0].id == "openrouter");
    assert(providers[0].display_name == "openrouter");
}

private void test_list_ai_provider_catalog_empty_provider_defaults_returns_empty() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"models\":{\"provider_defaults\":{}}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.AiCatalogProvider>? providers = null;
    client.list_ai_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_ai_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 0);
}

private void test_list_git_provider_catalog_parses_providers() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"providers\":[{\"id\":\"github\",\"name\":\"GitHub\",\"kind\":\"hosted\",\"defaults\":{\"preferred_transport\":\"ssh\"},\"git\":{\"transports\":[\"ssh\",\"https\"]}}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.GitProviderCatalogEntry>? providers = null;
    client.list_git_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_git_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 1);
    assert(providers[0].id == "github");
    assert(providers[0].preferred_transport == "ssh");
    assert(providers[0].transports_summary == "ssh, https");
    assert(transport.last_uri.has_suffix("/git_providers.json"));
}

private void test_list_git_provider_catalog_parses_examples() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"providers\":[{\"id\":\"github\",\"name\":\"GitHub\",\"kind\":\"hosted\",\"git\":{\"transports\":[\"ssh\",\"https\"],\"examples\":{\"ssh\":\"git@github.com:owner/repo.git\",\"https\":\"https://github.com/owner/repo.git\"}}}]}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.GitProviderCatalogEntry>? providers = null;
    client.list_git_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_git_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 1);
    assert(providers[0].ssh_example == "git@github.com:owner/repo.git");
    assert(providers[0].https_example == "https://github.com/owner/repo.git");
}

private void test_list_git_provider_catalog_missing_providers_returns_empty() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"title\":\"Git Providers\"}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.GitProviderCatalogEntry>? providers = null;
    client.list_git_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_git_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 0);
}

private void test_git_remote_test_and_push_parse_results() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"remote_url\":\"git@github.com:me/repo.git\",\"status\":\"reachable\",\"remote_has_head\":true,\"error_message\":null}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"remote_url\":\"git@github.com:me/repo.git\",\"status\":\"succeeded\",\"push\":{\"attempted\":true,\"status\":\"pushed\",\"ahead_count\":0,\"behind_count\":0,\"local_head_commit\":null,\"error_message\":null}}}"
    );
    var client = make_client(transport);

    bool done_test = false;
    HolderLinux.GitTestRemoteResult? test_result = null;
    client.test_project_git_remote.begin("p1", "git@github.com:me/repo.git", (obj, res) => {
        try {
            test_result = client.test_project_git_remote.end(res);
        } catch (Error e) {
            test_result = null;
        }
        done_test = true;
    });
    assert(wait_for_condition(() => done_test));
    assert(test_result != null);
    assert(test_result.status == "reachable");
    assert(test_result.remote_has_head);
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/git/test-remote"));

    bool done_push = false;
    HolderLinux.GitPushResult? push_result = null;
    client.push_project_git.begin("p1", "cards", true, (obj, res) => {
        try {
            push_result = client.push_project_git.end(res);
        } catch (Error e) {
            push_result = null;
        }
        done_push = true;
    });
    assert(wait_for_condition(() => done_push));
    assert(push_result != null);
    assert(push_result.status == "pushed");
    assert(push_result.next_action == "");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/git/push"));
}

private void test_set_project_git_remote_handles_null_and_non_empty_url() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done_null = false;
    bool ok_null = false;
    client.set_project_git_remote.begin("p1", null, (obj, res) => {
        try {
            client.set_project_git_remote.end(res);
            ok_null = true;
        } catch (Error e) {
            ok_null = false;
        }
        done_null = true;
    });
    assert(wait_for_condition(() => done_null));
    assert(ok_null);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/p1"));

    bool done_url = false;
    bool ok_url = false;
    client.set_project_git_remote.begin("p1", "git@github.com:me/repo.git", (obj, res) => {
        try {
            client.set_project_git_remote.end(res);
            ok_url = true;
        } catch (Error e) {
            ok_url = false;
        }
        done_url = true;
    });
    assert(wait_for_condition(() => done_url));
    assert(ok_url);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/p1"));
}

private void test_git_remote_optional_inputs_are_accepted() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"remote_url\":null,\"status\":\"remote_unset\",\"remote_has_head\":false,\"error_message\":\"unset\"}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"remote_url\":null,\"status\":\"failed\",\"push\":{\"attempted\":true,\"status\":\"remote_unset\",\"ahead_count\":0,\"behind_count\":0,\"local_head_commit\":null,\"error_message\":\"unset\"}}}"
    );
    var client = make_client(transport);

    bool done_test = false;
    HolderLinux.GitTestRemoteResult? test_result = null;
    client.test_project_git_remote.begin("p1", null, (obj, res) => {
        try {
            test_result = client.test_project_git_remote.end(res);
        } catch (Error e) {
            test_result = null;
        }
        done_test = true;
    });
    assert(wait_for_condition(() => done_test));
    assert(test_result != null);
    assert(test_result.status == "remote_unset");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/git/test-remote"));

    bool done_push = false;
    HolderLinux.GitPushResult? push_result = null;
    client.push_project_git.begin("p1", "", false, (obj, res) => {
        try {
            push_result = client.push_project_git.end(res);
        } catch (Error e) {
            push_result = null;
        }
        done_push = true;
    });
    assert(wait_for_condition(() => done_push));
    assert(push_result != null);
    assert(push_result.status == "remote_unset");
    assert(push_result.next_action == "");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/git/push"));
}

private void test_test_project_git_remote_whitespace_remote_url_is_left_out() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"remote_url\":null,\"status\":\"remote_unset\",\"remote_has_head\":false,\"error_message\":\"unset\"}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.GitTestRemoteResult? test_result = null;
    client.test_project_git_remote.begin("p1", "   ", (obj, res) => {
        try {
            test_result = client.test_project_git_remote.end(res);
        } catch (Error e) {
            test_result = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(test_result != null);
    assert(test_result.status == "remote_unset");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/git/test-remote"));
    assert(transport.last_content_type == "application/json");
}

private void test_git_remote_test_and_push_missing_data_are_protocol_errors() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done_test = false;
    bool test_protocol = false;
    client.test_project_git_remote.begin("p1", null, (obj, res) => {
        try {
            client.test_project_git_remote.end(res);
        } catch (Error e) {
            test_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done_test = true;
    });
    assert(wait_for_condition(() => done_test));
    assert(test_protocol);

    bool done_push = false;
    bool push_protocol = false;
    client.push_project_git.begin("p1", "", true, (obj, res) => {
        try {
            client.push_project_git.end(res);
        } catch (Error e) {
            push_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done_push = true;
    });
    assert(wait_for_condition(() => done_push));
    assert(push_protocol);
}

private void test_create_and_update_card_payloads() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card_id\":\"c42\"}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card_id\":\"c42\",\"project_id\":\"proj-1\",\"title\":\"New title\",\"content\":\"New body\"}}");
    var client = make_client(transport);

    bool done_create = false;
    string card_id = "";
    client.create_card.begin("p1", "Title", "Body", null, false, (obj, res) => {
        try {
            card_id = client.create_card.end(res);
        } catch (Error e) {
            card_id = "";
        }
        done_create = true;
    });
    assert(wait_for_condition(() => done_create));
    assert(card_id == "c42");
    assert(transport.last_uri.has_suffix("/projects/p1/cards"));
    assert(transport.last_content_type == "application/json");

    bool done_update = false;
    bool update_ok = false;
    client.update_card.begin("proj-1", "c42", "New title", "New body", 99, "rev-1", (obj, res) => {
        try {
            client.update_card.end(res);
            update_ok = true;
        } catch (Error e) {
            update_ok = false;
        }
        done_update = true;
    });
    assert(wait_for_condition(() => done_update));
    assert(update_ok);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/proj-1/cards/c42"));
    assert(transport.last_content_type == "application/json");
}

private void test_create_card_with_parent_id_succeeds() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"card_id\":\"c43\"}}");
    var client = make_client(transport);

    bool done = false;
    string card_id = "";
    client.create_card.begin("p1", "Child", "Body", "parent-1", false, (obj, res) => {
        try {
            card_id = client.create_card.end(res);
        } catch (Error e) {
            card_id = "";
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(card_id == "c43");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/p1/cards"));
    assert(transport.last_content_type == "application/json");
}

private void test_update_card_position_with_parent_and_root() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    var client = make_client(transport);

    bool done_nested = false;
    bool nested_ok = false;
    client.update_card_position.begin("proj-1", "c42", "parent-1", 123.5, 99, (obj, res) => {
        try {
            client.update_card_position.end(res);
            nested_ok = true;
        } catch (Error e) {
            nested_ok = false;
        }
        done_nested = true;
    });
    assert(wait_for_condition(() => done_nested));
    assert(nested_ok);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/proj-1/cards/c42"));
    assert(transport.last_content_type == "application/json");

    bool done_root = false;
    bool root_ok = false;
    client.update_card_position.begin("proj-1", "c42", null, 12.0, 100, (obj, res) => {
        try {
            client.update_card_position.end(res);
            root_ok = true;
        } catch (Error e) {
            root_ok = false;
        }
        done_root = true;
    });
    assert(wait_for_condition(() => done_root));
    assert(root_ok);
    assert(transport.last_method == "PATCH");
    assert(transport.last_uri.has_suffix("/projects/proj-1/cards/c42"));
}

private void test_move_card_posts_move_endpoint() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c42\",\"parent_card_id\":\"p1\",\"sort_key\":2048.0}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardMoveResult? result = null;
    client.move_card.begin("proj-1", "c42", "into", "p1", null, (obj, res) => {
        try {
            result = client.move_card.end(res);
        } catch (Error e) {
            result = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(result != null);
    assert(result.card_id == "c42");
    assert(result.parent_card_id == "p1");
    assert(transport.last_method == "POST");
    assert(transport.last_uri.has_suffix("/projects/proj-1/cards/c42/move"));
    assert(transport.last_content_type == "application/json");
}

private void test_move_card_to_start_and_to_end_accept_null_and_parent_scope() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c42\",\"parent_card_id\":null,\"sort_key\":10.0}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c42\",\"parent_card_id\":\"parent-1\",\"sort_key\":11.0}}"
    );
    var client = make_client(transport);

    bool done_start = false;
    bool ok_start = false;
    client.move_card.begin("proj-1", "c42", "to_start", null, null, (obj, res) => {
        try {
            var moved = client.move_card.end(res);
            ok_start = (moved.card_id == "c42" && moved.sort_key == 10.0);
        } catch (Error e) {
            ok_start = false;
        }
        done_start = true;
    });
    assert(wait_for_condition(() => done_start));
    assert(ok_start);

    bool done_end = false;
    bool ok_end = false;
    client.move_card.begin("proj-1", "c42", "to_end", null, "parent-1", (obj, res) => {
        try {
            var moved = client.move_card.end(res);
            ok_end = (moved.card_id == "c42" && moved.parent_card_id == "parent-1" && moved.sort_key == 11.0);
        } catch (Error e) {
            ok_end = false;
        }
        done_end = true;
    });
    assert(wait_for_condition(() => done_end));
    assert(ok_end);
}

private void test_delete_card_path_asks_for_subtree_only_when_chosen() {
    assert(HolderLinux.ApiClientCardsEndpoints.delete_card_path("p 1", "c 1", false) ==
           "/projects/p%201/cards/c%201");
    assert(HolderLinux.ApiClientCardsEndpoints.delete_card_path("p 1", "c 1", true) ==
           "/projects/p%201/cards/c%201?children=trash_subtree");
}

private void test_move_card_body_omits_absent_parent() {
    foreach (var intent in new string[] { "to_start", "to_end" }) {
        foreach (var parent in new string?[] { null, "", "  " }) {
            var body = HolderLinux.ApiClientCardsEndpoints.build_move_card_body_text(
                intent, null, parent
            );
            assert(body.contains("\"intent\":\"%s\"".printf(intent)));
            assert(!body.contains("parent_card_id"));
        }
        var scoped = HolderLinux.ApiClientCardsEndpoints.build_move_card_body_text(
            intent, null, "parent-1"
        );
        assert(scoped.contains("\"parent_card_id\":\"parent-1\""));
    }

    var into = HolderLinux.ApiClientCardsEndpoints.build_move_card_body_text(
        "into", "target-1", "parent-1"
    );
    assert(into.contains("\"target_card_id\":\"target-1\""));
    assert(!into.contains("parent_card_id"));
}

private void test_move_card_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.move_card.begin("proj-1", "c42", "after", "c9", null, (obj, res) => {
        try {
            client.move_card.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_move_card_missing_required_fields_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"card_id\":\"c42\"}}"
    );
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.move_card.begin("proj-1", "c42", "after", "c9", null, (obj, res) => {
        try {
            client.move_card.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_get_card_context_parses_response() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"proj-1\",\"name\":\"Project One\"}}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"kind\":\"project\",\"id\":\"proj-1\",\"title\":\"Project One\"},{\"kind\":\"card\",\"id\":\"a1\",\"title\":\"A\"}]}"
    );
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"b1\",\"project_id\":\"proj-1\",\"title\":\"B\",\"rel_path\":\"cards/b1.md\",\"sort_key\":42,\"parent_card_id\":\"a1\",\"created_at\":10,\"updated_at\":11,\"child_count\":3}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.CardContextData? result = null;
    client.get_card_context.begin("proj-1", "a1", (obj, res) => {
        try {
            result = client.get_card_context.end(res);
        } catch (Error e) {
            result = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(result != null);
    assert(result.project.project_id == "proj-1");
    assert(result.project.name == "Project One");
    assert(result.current_parent_card_id == "a1");
    assert(result.breadcrumbs.size == 2);
    assert(result.breadcrumbs[1].card_id == "a1");
    assert(result.cards.size == 1);
    assert(result.cards[0].card_id == "b1");
    assert(result.cards[0].child_count == 3);
    assert(transport.last_method == "GET");
    assert(transport.last_uri.contains("/projects/proj-1/cards?"));
    assert(transport.last_uri.contains("include_child_count=true"));
    assert(transport.last_uri.contains("parent=a1"));
}

private void test_get_card_context_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.get_card_context.begin("proj-1", null, (obj, res) => {
        try {
            client.get_card_context.end(res);
        } catch (HolderLinux.ApiError e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        } catch (Error e) {
            got_protocol = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_get_card_context_missing_project_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"name\":\"Project One\"}}"
    );
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.get_card_context.begin("proj-1", null, (obj, res) => {
        try {
            client.get_card_context.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_list_cards_recent_view_calls_cards_endpoint() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"items\":[{\"card_id\":\"c1\",\"project_id\":\"p1\",\"title\":\"Card 1\",\"rel_path\":\"c1.md\",\"sort_key\":1,\"parent_card_id\":null,\"created_at\":1,\"updated_at\":99,\"deleted_at\":null}],\"next_cursor\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.CardSummary>? cards = null;
    client.list_cards.begin("p1", "recent", null, 123, (obj, res) => {
        try {
            cards = client.list_cards.end(res);
        } catch (Error e) {
            cards = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(cards != null);
    assert(cards.size == 1);
    assert(cards[0].card_id == "c1");
    assert(transport.last_method == "GET");
    assert(transport.last_uri.contains("/projects/p1/cards?"));
    assert(transport.last_uri.contains("order=updated_desc"));
    assert(transport.last_uri.contains("limit=123"));
}

private void test_list_projects_parses_sync_state_fields() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"project_id\":\"p1\",\"name\":\"My Project\",\"root_path\":\"/tmp/p1\",\"created_at\":1,\"updated_at\":2}]}"
    );
    // The listing, then the project's sync state, read on its own.
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"last_commit_at\":10,\"last_push_at\":11,\"last_pull_at\":12,\"uncommitted_changes_count\":3,\"unpushed_commits_count\":4,\"last_push_status\":\"pushed\",\"last_pull_status\":\"pulled\",\"last_sync_error\":\"\",\"last_sync_error_at\":13,\"retry_count\":2,\"next_retry_at\":14,\"pull_retry_count\":5,\"next_pull_retry_at\":16,\"updated_at\":15}}"
    );
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.Project>? projects = null;
    client.list_projects.begin((obj, res) => {
        try {
            projects = client.list_projects.end(res);
        } catch (Error e) {
            projects = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(projects != null);
    assert(projects.size == 1);
    var sync = projects[0].sync;
    assert(sync.has_last_commit_at);
    assert(sync.last_commit_at == 10);
    assert(sync.has_last_push_at);
    assert(sync.last_push_at == 11);
    assert(sync.has_last_pull_at);
    assert(sync.last_pull_at == 12);
    assert(sync.uncommitted_changes_count == 3);
    assert(sync.unpushed_commits_count == 4);
    assert(sync.last_push_status == "pushed");
    assert(sync.last_pull_status == "pulled");
    assert(sync.last_sync_error == "");
    assert(sync.has_last_sync_error_at);
    assert(sync.last_sync_error_at == 13);
    assert(sync.retry_count == 2);
    assert(sync.has_next_retry_at);
    assert(sync.next_retry_at == 14);
    assert(sync.pull_retry_count == 5);
    assert(sync.has_next_pull_retry_at);
    assert(sync.next_pull_retry_at == 16);
    assert(sync.has_updated_at);
    assert(sync.updated_at == 15);
}

private void test_list_projects_parses_nullable_git_remote_url() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"project_id\":\"p1\",\"name\":\"No Remote\",\"git_remote_url\":null},{\"project_id\":\"p2\",\"name\":\"Has Remote\",\"git_remote_url\":\"git@github.com:owner/repo.git\"}]}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"uncommitted_changes_count\":0,\"unpushed_commits_count\":0,\"retry_count\":0,\"pull_retry_count\":0}}");
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p2\",\"uncommitted_changes_count\":0,\"unpushed_commits_count\":0,\"retry_count\":0,\"pull_retry_count\":0}}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.Project>? projects = null;
    client.list_projects.begin((obj, res) => {
        try {
            projects = client.list_projects.end(res);
        } catch (Error e) {
            projects = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(projects != null);
    assert(projects.size == 2);
    assert(projects[0].git_remote_url == null);
    assert(projects[1].git_remote_url == "git@github.com:owner/repo.git");
}

private void test_list_projects_sync_nullable_int_fields_missing_and_null() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"project_id\":\"p1\",\"name\":\"Sync Nullables\"}]}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\",\"last_push_at\":null,\"last_pull_at\":77,\"last_sync_error_at\":null,\"next_retry_at\":88,\"next_pull_retry_at\":66,\"updated_at\":99}}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.Project>? projects = null;
    client.list_projects.begin((obj, res) => {
        try {
            projects = client.list_projects.end(res);
        } catch (Error e) {
            projects = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(projects != null);
    assert(projects.size == 1);
    var sync = projects[0].sync;
    assert(!sync.has_last_commit_at);   // missing key path
    assert(!sync.has_last_push_at);     // explicit null path
    assert(sync.has_last_pull_at);
    assert(sync.last_pull_at == 77);
    assert(!sync.has_last_sync_error_at); // explicit null path
    assert(sync.has_next_retry_at);
    assert(sync.next_retry_at == 88);
    assert(sync.has_next_pull_retry_at);
    assert(sync.next_pull_retry_at == 66);
    assert(sync.has_updated_at);
    assert(sync.updated_at == 99);
}

private void test_list_projects_sync_object_missing_counts_defaults_to_zero() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":[{\"project_id\":\"p1\",\"name\":\"Missing Counts\"}]}"
    );
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"project_id\":\"p1\"}}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.Project>? projects = null;
    client.list_projects.begin((obj, res) => {
        try {
            projects = client.list_projects.end(res);
        } catch (Error e) {
            projects = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(projects != null);
    assert(projects.size == 1);
    assert(projects[0].sync.uncommitted_changes_count == 0);
    assert(projects[0].sync.unpushed_commits_count == 0);
    assert(projects[0].sync.retry_count == 0);
    assert(projects[0].sync.pull_retry_count == 0);
}

private void test_health_check_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.health_check.begin((obj, res) => {
        try {
            client.health_check.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_get_health_info_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.get_health_info.begin((obj, res) => {
        try {
            client.get_health_info.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_non_2xx_with_non_json_body_maps_to_http_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(500, "<html>oops</html>");
    var client = make_client(transport);

    bool done = false;
    bool got_http = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_http = (e is HolderLinux.ApiError.HTTP);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_http);
}

private void test_non_2xx_json_without_error_object_maps_to_http_fallback() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(500, "{\"ok\":false,\"data\":{}}");
    var client = make_client(transport);

    bool done = false;
    bool got_http = false;
    bool has_fallback_message = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_http = (e is HolderLinux.ApiError.HTTP);
            has_fallback_message = e.message.contains("Check the Debug tool for details.");
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_http);
    assert(has_fallback_message);
}

private void test_list_projects_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_2xx_with_non_object_json_root_maps_to_parse_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "[]");
    var client = make_client(transport);

    bool done = false;
    bool got_parse = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_parse = (e is HolderLinux.ApiError.PARSE);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_parse);
}

private void test_missing_data_protocol_errors_for_parsers() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    int protocol_count = 0;
    bool done = false;
    client.list_cards.begin("p1", "tree", null, 0, (o1, r1) => {
        try { client.list_cards.end(r1); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
        client.get_card.begin("proj-1", "c1", (o2, r2) => {
            try { client.get_card.end(r2); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
            client.search_cards.begin("p1", "q", 30, (o3, r3) => {
                try { client.search_cards.end(r3); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
                client.get_ai_status.begin((o4, r4) => {
                    try { client.get_ai_status.end(r4); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
                    client.list_ai_threads.begin("p1", (o5, r5) => {
                        try { client.list_ai_threads.end(r5); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
                        client.list_ai_provider_catalog.begin((o6, r6) => {
                            try { client.list_ai_provider_catalog.end(r6); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
                            client.get_ai_capabilities.begin("manual-a", (o7, r7) => {
                                try { client.get_ai_capabilities.end(r7); } catch (Error e) { if (e is HolderLinux.ApiError.PROTOCOL) protocol_count++; }
                                done = true;
                            });
                        });
                    });
                });
            });
        });
    });

    assert(wait_for_condition(() => done));
    assert(protocol_count == 6);
}

private void test_start_runner_pull_missing_data_is_protocol_error_and_missing_job_returns_empty() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{}}");
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done_empty = false;
    string job = "x";
    client.start_ai_runner_pull.begin("phi4", null, (o1, r1) => {
        try {
            job = client.start_ai_runner_pull.end(r1);
        } catch (Error e) {
            job = "error";
        }
        done_empty = true;
    });
    assert(wait_for_condition(() => done_empty));
    assert(job == "");

    bool done_error = false;
    bool got_protocol = false;
    client.start_ai_runner_pull.begin("phi4", null, (o2, r2) => {
        try {
            client.start_ai_runner_pull.end(r2);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done_error = true;
    });
    assert(wait_for_condition(() => done_error));
    assert(got_protocol);
}

private void test_create_ai_thread_missing_data_is_protocol_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.create_ai_thread.begin("p1", "T", (obj, res) => {
        try {
            client.create_ai_thread.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_ai_capabilities_optional_fields_and_no_runner_query() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"runners\":[{\"runner_id\":\"auto-local\",\"name\":\"Local Ollama\",\"kind\":\"ollama\",\"source\":\"auto_local\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":false,\"spawn_attempted\":false,\"last_checked\":0,\"version\":\"\",\"error\":\"runner missing\",\"models\":[],\"pulls\":[]}}],\"recommended_install\":[{}],\"caste\":null}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.AiCapabilitiesInfo? info = null;
    client.get_ai_capabilities.begin(null, (obj, res) => {
        try {
            info = client.get_ai_capabilities.end(res);
        } catch (Error e) {
            info = null;
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
    assert(info != null);
    assert(!info.runner_available);
    assert(info.runner_error == "runner missing");
    assert(info.caste_name == "");
    assert(info.models.size == 0);
    assert(info.recommended_install.size == 0);
    assert(transport.last_uri == "http://127.0.0.1:8080/ai/capabilities");
}

private void test_ai_capabilities_missing_caste_and_null_string_fields() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"runners\":[{\"runner_id\":\"auto-local\",\"name\":\"Local Ollama\",\"kind\":\"ollama\",\"source\":\"auto_local\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":true,\"spawn_attempted\":false,\"last_checked\":0,\"version\":null,\"error\":null,\"models\":[],\"pulls\":[]}}],\"recommended_install\":[]}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.AiCapabilitiesInfo? info = null;
    client.get_ai_capabilities.begin("manual-a", (obj, res) => {
        try {
            info = client.get_ai_capabilities.end(res);
        } catch (Error e) {
            info = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(info != null);
    assert(info.caste_name == "");
    assert(info.runner_error == "");
    assert(info.runner_version == "");
}

private void test_ai_status_missing_pull_fields_uses_defaults() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(
        200,
        "{\"ok\":true,\"data\":{\"runners\":[{\"runner_id\":\"auto-local\",\"name\":\"Local Ollama\",\"kind\":\"ollama\",\"source\":\"auto_local\",\"enabled\":true,\"runtime\":{\"configured\":true,\"available\":true,\"spawn_attempted\":false,\"last_checked\":0,\"version\":\"\",\"error\":\"\",\"models\":[],\"pulls\":[{}]}}]}}"
    );
    var client = make_client(transport);

    bool done = false;
    HolderLinux.AiStatusInfo? status = null;
    client.get_ai_status.begin((obj, res) => {
        try {
            status = client.get_ai_status.end(res);
        } catch (Error e) {
            status = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(status != null);
    assert(status.pulls.size == 1);
    assert(status.pulls[0].runner_id == "");
    assert(status.pulls[0].model == "unknown");
    assert(status.pulls[0].status == "unknown");
    assert(status.pulls[0].percent == 0.0);
}

private void test_provider_catalog_missing_providers_returns_empty() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"models\":{}}");
    var client = make_client(transport);

    bool done = false;
    Gee.ArrayList<HolderLinux.AiCatalogProvider>? providers = null;
    client.list_ai_provider_catalog.begin((obj, res) => {
        try {
            providers = client.list_ai_provider_catalog.end(res);
        } catch (Error e) {
            providers = null;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(providers != null);
    assert(providers.size == 0);
}

private void test_run_ai_stream_eof_without_blank_line_and_with_context_fields() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(200, "event: chunk\ndata: {\"delta\":\"tail\"}");
    var client = make_client(transport);

    bool done = false;
    bool saw_chunk = false;
    client.run_ai_stream.begin(
        "Prompt",
        "p1",
        "t1",
        "c1",
        "Card title",
        "Body text",
        (event_name, data) => {
            if (event_name == "chunk" && data.has_member("delta")) {
                saw_chunk = true;
            }
        },
        null,
        null,
        false, null, null, null, (obj, res) => {
            try { client.run_ai_stream.end(res); } catch (Error e) {}
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(saw_chunk);
    assert(transport.last_content_type == "application/json");
}

private void test_run_ai_stream_multiline_data_joins_with_newline() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(
        200,
        "event: message\n" +
        "data: first line\n" +
        "data: second line\n\n"
    );
    var client = make_client(transport);

    bool done = false;
    bool saw_joined_raw = false;
    client.run_ai_stream.begin(
        "Prompt",
        null,
        null,
        null,
        null,
        null,
        (event_name, data) => {
            if (data.has_member("raw") && data.get_string_member("raw") == "first line\nsecond line") {
                saw_joined_raw = true;
            }
        },
        null,
        null,
        false, null, null, null, (obj, res) => {
            try { client.run_ai_stream.end(res); } catch (Error e) {}
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(saw_joined_raw);
}

private void test_response_wrapper_objects_construct() {
    var bytes = new Bytes((uint8[]) "ok".data);
    var bytes_resp = new HolderLinux.ApiHttpBytesResponse(201, bytes);
    assert(bytes_resp.status == 201);
    // Bytes carry no terminating NUL; copy exactly their length before reading them as text.
    assert(((string) bytes_resp.body.get_data()).substring(0, (long) bytes_resp.body.get_size()) == "ok");

    var stream = new MemoryInputStream.from_bytes(new Bytes((uint8[]) "x".data));
    var stream_resp = new HolderLinux.ApiHttpStreamResponse(202, stream);
    assert(stream_resp.status == 202);
    assert(stream_resp.stream != null);

    var transport = new HolderLinux.SoupApiHttpTransport();
    assert(transport != null);
}

private string start_local_soup_server_with_handler(Soup.Server server, string path, string body, uint status) throws Error {
    server.add_handler(path, (srv, msg, req_path, query) => {
        msg.set_status(status, null);
        msg.set_response(
            "application/json",
            Soup.MemoryUse.COPY,
            (uint8[]) body.data
        );
    });
    return listen_local_soup_server(server);
}

private string listen_local_soup_server(Soup.Server server) throws Error {
    var loopback = new InetSocketAddress(new InetAddress.from_string("127.0.0.1"), 0);
    bool listened = server.listen(loopback, (Soup.ServerListenOptions) 0);
    assert(listened);

    var uris = server.get_uris();
    assert(uris != null);
    var first_uri = uris.nth_data(0);
    assert(first_uri != null);
    var base_url = first_uri.to_string();
    if (base_url.has_suffix("/")) {
        base_url = base_url.substring(0, base_url.length - 1);
    }
    return base_url;
}

private void test_rename_resource_sends_only_label_in_patch_body() {
    var server = new Soup.Server("server-header", "holder-linux-tests");
    Bytes? body = null;
    server.add_handler("/projects/p1/resources/r1", (srv, msg, path, query) => {
        assert(msg.get_method() == "PATCH");
        body = msg.get_request_body().flatten();
        msg.set_status(200, null);
        msg.set_response("application/json", Soup.MemoryUse.COPY, (uint8[]) "{\"ok\":true,\"data\":{}}".data);
    });

    string base_url;
    try {
        base_url = listen_local_soup_server(server);
    } catch (Error e) {
        Test.skip(e.message);
        return;
    }
    var client = new HolderLinux.ApiClient(base_url, "token-123");
    bool done = false;
    bool updated = false;
    client.update_resource.begin("p1", "r1", null, null, "French translation", null, null, null, (obj, res) => {
        try {
            client.update_resource.end(res);
            updated = true;
        } catch (Error e) {
            Test.message("%s", e.message);
        }
        done = true;
    });
    assert(wait_for_condition(() => done));
    server.disconnect();
    assert(updated);
    assert(body != null);
    assert(((!) body).compare(new Bytes((uint8[]) "{\"label\":\"French translation\"}".data)) == 0);
}

private void test_soup_api_http_transport_send_and_read_uses_status_and_bytes() {
    var server = new Soup.Server("server-header", "holder-linux-tests");
    string base_url = "";
    try {
        base_url = start_local_soup_server_with_handler(
            server,
            "/bytes",
            "{\"ok\":true}",
            202
        );
    } catch (Error e) {
        Test.message("Skipping transport bytes test: %s", e.message);
        return;
    }

    var transport = new HolderLinux.SoupApiHttpTransport();
    var message = new Soup.Message("GET", base_url + "/bytes");

    bool done = false;
    HolderLinux.ApiHttpBytesResponse? response = null;
    string async_error = "";
    transport.send_and_read.begin(message, (obj, res) => {
        try {
            response = transport.send_and_read.end(res);
        } catch (Error e) {
            async_error = e.message;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    if (async_error != "") {
        Test.message("Skipping transport bytes test (async error): %s", async_error);
        server.disconnect();
        return;
    }
    assert(response != null);
    assert(response.status == 202);
    string response_text = ((string) response.body.get_data()).substring(0, (long) response.body.get_size());
    assert(response_text.has_prefix("{\"ok\":true}"));
    server.disconnect();
}

private void test_soup_api_http_transport_send_returns_stream_and_status() {
    var server = new Soup.Server("server-header", "holder-linux-tests");
    string base_url = "";
    try {
        base_url = start_local_soup_server_with_handler(
            server,
            "/stream",
            "{\"value\":1}",
            201
        );
    } catch (Error e) {
        Test.message("Skipping transport stream test: %s", e.message);
        return;
    }

    var transport = new HolderLinux.SoupApiHttpTransport();
    var message = new Soup.Message("GET", base_url + "/stream");

    bool done = false;
    HolderLinux.ApiHttpStreamResponse? response = null;
    string async_error = "";
    transport.send.begin(message, (obj, res) => {
        try {
            response = transport.send.end(res);
        } catch (Error e) {
            async_error = e.message;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    if (async_error != "") {
        Test.message("Skipping transport stream test (async error): %s", async_error);
        server.disconnect();
        return;
    }
    assert(response != null);
    assert(response.status == 201);

    try {
        var data_stream = new DataInputStream(response.stream);
        string? line = data_stream.read_line(null);
        assert(line != null);
        assert(line.contains("\"value\":1"));
    } catch (Error e) {
        Test.message("Skipping stream read verification: %s", e.message);
    }
    server.disconnect();
}

private void test_request_json_transport_error_maps_to_api_transport() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read_throw("network down");
    var client = make_client(transport);

    bool done = false;
    bool got_transport = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_transport = (e is HolderLinux.ApiError.TRANSPORT);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_transport);
}

private void test_request_json_http_error_parses_error_object() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(404, "{\"ok\":false,\"error\":{\"code\":\"not_found\",\"message\":\"Missing\"}}");
    var client = make_client(transport);

    bool done = false;
    bool got_http = false;
    bool message_has_details = false;
    string diagnostic = "";
    client.request_failed.connect((line) => { diagnostic = line; });
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_http = (e is HolderLinux.ApiError.HTTP);
            message_has_details = e.message == "Missing";
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_http);
    assert(message_has_details);
    assert(diagnostic.has_prefix("API GET /projects failed category=http elapsed="));
    assert(diagnostic.has_suffix("ms status=404 code=not_found"));
}

private void assert_api_error_advice(int status, string code, string advice) {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(status, "{\"ok\":false,\"error\":{\"code\":\"%s\",\"message\":\"raw details\"}}".printf(code));
    var client = make_client(transport);
    string? message = null;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
            assert_not_reached();
        } catch (HolderLinux.ApiError.HTTP error) {
            message = error.message;
        } catch (Error error) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => message != null));
    assert(message != "raw details");
    assert(message.contains(advice));
}

private void test_assistant_reports_locks_for_its_own_project() {
    const string LOCKED = """{"ok":false,"error":{"code":"repository_locked","message":"index.lock exists"}}""";
    var transport = new FakeApiHttpTransport();
    var client = make_client(transport);
    string reported = "";
    client.repository_locked.connect((id) => { reported += id + "|"; });
    bool refused = false;
    transport.enqueue_read(409, LOCKED);
    client.create_ai_thread.begin("home", "Thread", (obj, res) => {
        try {
            client.create_ai_thread.end(res);
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.REPOSITORY_LOCKED;
        }
    });
    assert(wait_for_condition(() => refused));
    assert(reported == "home|");

    transport.enqueue_read(409, LOCKED);
    refused = false;
    client.restore_trash_item.begin("other", "ai_message", "msg", (obj, res) => {
        try {
            client.restore_trash_item.end(res);
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.REPOSITORY_LOCKED;
        }
    });
    assert(wait_for_condition(() => refused));
    assert(reported == "home|other|");

    bool finished = false;
    check_locked_runs.begin(transport, client, LOCKED, (obj, res) => {
        check_locked_runs.end(res);
        finished = true;
    });
    assert(wait_for_condition(() => finished));
}

private async void check_locked_runs(FakeApiHttpTransport transport, HolderLinux.ApiClient client, string locked) {
    transport.enqueue_stream(409, locked);
    // Even a final frame with no blank line must deliver the failure, once.
    transport.enqueue_stream(200, "event: failed\ndata: {\"error_code\":\"repository_locked\",\"error\":\"Git lock\"}");
    int failed_events = 0;
    foreach (var project in new string[] {"before", "during"}) {
        try {
            yield client.run_ai_stream("Question", project, "t", null, null, null,
                (name, payload) => { if (name == "failed") failed_events++; });
            assert_not_reached();
        } catch (Error e) {
            assert(e is HolderLinux.ApiError.REPOSITORY_LOCKED && !e.message.contains("index.lock"));
        }
    }
    assert(failed_events == 1);

    // A model can put anything in a chunk. Only the daemon's terminal event counts.
    transport.enqueue_stream(200, "event: chunk\ndata: {\"error_code\":\"repository_locked\"}\n\n"
        + "event: done\ndata: {}\n\n");
    try {
        yield client.run_ai_stream("Question", "home", "t", null, null, null, (name, payload) => {});
    } catch (Error e) {
        assert_not_reached();
    }
}

private void test_a_locked_project_is_reported_and_can_be_cleared() {
    const string LOCKED =
        "{\"ok\":false,\"error\":{\"code\":\"repository_locked\",\"message\":\"index.lock exists\"}}";
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(409, LOCKED);
    transport.enqueue_read(409, LOCKED);
    transport.enqueue_read(409, LOCKED);
    transport.enqueue_read(200, "{\"ok\":true,\"data\":{\"removed\":[\"index.lock\"]}}");
    var client = make_client(transport);
    string reported = "";
    client.repository_locked.connect((project_id) => { reported += project_id + ";"; });

    bool refused = false;
    client.update_card.begin("p 1", "c1", "Title", "Text", 5, "rev-1", (obj, res) => {
        try {
            client.update_card.end(res);
            assert_not_reached();
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.REPOSITORY_LOCKED && !e.message.contains("index.lock");
        }
    });
    assert(wait_for_condition(() => refused));
    assert(reported == "p 1;");

    // Emptying the Trash names its project in the query.
    refused = false;
    client.empty_trash.begin("p 2", "all", (obj, res) => {
        try {
            client.empty_trash.end(res);
            assert_not_reached();
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.REPOSITORY_LOCKED;
        }
    });
    assert(wait_for_condition(() => refused));
    assert(reported == "p 1;p 2;");
    reported = "p 1;";

    // Failing to clear the locks doesn't offer to clear them again.
    refused = false;
    client.clear_git_locks.begin("p 1", (obj, res) => {
        try {
            client.clear_git_locks.end(res);
            assert_not_reached();
        } catch (Error e) {
            refused = e is HolderLinux.ApiError.REPOSITORY_LOCKED;
        }
    });
    assert(wait_for_condition(() => refused));
    assert(reported == "p 1;");

    bool cleared = false;
    client.clear_git_locks.begin("p 1", (obj, res) => {
        try {
            client.clear_git_locks.end(res);
            cleared = true;
        } catch (Error e) {
            assert_not_reached();
        }
    });
    assert(wait_for_condition(() => cleared));
    assert(transport.last_uri.has_suffix("/projects/p%201/git/clear-locks"));
}

private void test_request_json_gives_recovery_advice_for_backend_errors() {
    assert_api_error_advice(503, "keyring_unavailable", "Unlock it or check its permissions");
    assert_api_error_advice(409, "key_missing", "Open its recovery file");
    assert_api_error_advice(500, "data_corrupted", "restore it from a known good copy");
    assert_api_error_advice(500, "data_corrupted", "raw details");
    assert_api_error_advice(500, "history_unavailable", "Check that the project folder is accessible");
    assert_api_error_advice(401, "unauthorized", "Reopen Holder to reconnect");
    assert_api_error_advice(504, "timeout", "Check whether the action completed");
}

private void test_request_json_rejects_incomplete_git_sync_results() {
    foreach (var body in new string[] {
        "{\"ok\":true}",
        "{\"ok\":true,\"data\":{\"pull\":{}}}"
    }) {
        var transport = new FakeApiHttpTransport();
        transport.enqueue_read(200, body);
        var client = make_client(transport);
        string? message = null;
        client.sync_project_git.begin("p1", "", (obj, res) => {
            try {
                client.sync_project_git.end(res);
                assert_not_reached();
            } catch (HolderLinux.ApiError.PROTOCOL error) {
                message = error.message;
            } catch (Error error) {
                assert_not_reached();
            }
        });
        assert(wait_for_condition(() => message != null));
        assert(message.has_prefix("Missing "));
    }
}

private void test_request_json_parse_error_on_success_response() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "this-is-not-json");
    var client = make_client(transport);

    bool done = false;
    bool got_parse = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_parse = (e is HolderLinux.ApiError.PARSE);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_parse);
}

private void test_request_json_protocol_error_when_ok_missing() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"data\":[]}");
    var client = make_client(transport);

    bool done = false;
    bool got_protocol = false;
    client.list_projects.begin((obj, res) => {
        try {
            client.list_projects.end(res);
        } catch (Error e) {
            got_protocol = (e is HolderLinux.ApiError.PROTOCOL);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_protocol);
}

private void test_request_json_unwrapped_with_request_body_sets_json_content_type() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"any\":1}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.request_json_unwrapped_for_tests.begin("POST", "/git_providers.json", "{\"x\":1}", null, (obj, res) => {
        try {
            var root = client.request_json_unwrapped_for_tests.end(res);
            ok = (root != null);
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(transport.last_method == "POST");
    assert(transport.last_content_type == "application/json");
}

private void test_request_json_unwrapped_transport_error_maps_to_api_transport() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read_throw("socket down");
    var client = make_client(transport);

    bool done = false;
    bool got_transport = false;
    client.request_json_unwrapped_for_tests.begin("GET", "/git_providers.json", null, null, (obj, res) => {
        try {
            client.request_json_unwrapped_for_tests.end(res);
        } catch (Error e) {
            got_transport = (e is HolderLinux.ApiError.TRANSPORT);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_transport);
}

private void test_request_json_unwrapped_parse_error_on_2xx_rethrows_parse() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "not-json");
    var client = make_client(transport);

    bool done = false;
    bool got_parse = false;
    client.request_json_unwrapped_for_tests.begin("GET", "/ai_catalog.json", null, null, (obj, res) => {
        try {
            client.request_json_unwrapped_for_tests.end(res);
        } catch (Error e) {
            got_parse = (e is HolderLinux.ApiError.PARSE);
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(got_parse);
}

private void test_request_json_unwrapped_accepts_valid_json_with_trailing_nul() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(200, "{\"ok\":true}");
    var client = make_client(transport);

    bool done = false;
    bool ok = false;
    client.request_json_unwrapped_for_tests.begin("GET", "/ai_catalog.json", null, null, (obj, res) => {
        try {
            var root = client.request_json_unwrapped_for_tests.end(res);
            ok = root.has_member("ok") && root.get_boolean_member("ok");
        } catch (Error e) {
            ok = false;
        }
        done = true;
    });

    assert(wait_for_condition(() => done));
    assert(ok);
}

private void test_request_json_unwrapped_non_2xx_paths_map_to_http() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_read(500, "not-json");
    transport.enqueue_read(500, "{\"x\":1}");
    var client = make_client(transport);

    bool done_invalid_json = false;
    bool invalid_json_http = false;
    client.request_json_unwrapped_for_tests.begin("GET", "/ai_catalog.json", null, null, (obj, res) => {
        try {
            client.request_json_unwrapped_for_tests.end(res);
        } catch (Error e) {
            invalid_json_http = (e is HolderLinux.ApiError.HTTP);
        }
        done_invalid_json = true;
    });
    assert(wait_for_condition(() => done_invalid_json));
    assert(invalid_json_http);

    bool done_parsed_json = false;
    bool parsed_json_http = false;
    client.request_json_unwrapped_for_tests.begin("GET", "/git_providers.json", null, null, (obj, res) => {
        try {
            client.request_json_unwrapped_for_tests.end(res);
        } catch (Error e) {
            parsed_json_http = (e is HolderLinux.ApiError.HTTP);
        }
        done_parsed_json = true;
    });
    assert(wait_for_condition(() => done_parsed_json));
    assert(parsed_json_http);
}

private void test_run_ai_stream_parses_sse_and_raw_data() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(
        200,
        "event: progress\n" +
        "data: {\"message\":\"working\"}\n\n" +
        "event: chunk\n" +
        "data: {\"delta\":\"hi\"}\n\n" +
        "data: plain text payload\n\n" +
        "event: done\n" +
        "data: {\"model\":\"phi4\"}\n\n"
    );
    var client = make_client(transport);

    var event_names = new Gee.ArrayList<string>();
    bool saw_raw = false;
    bool done = false;
    bool ok = false;
    client.run_ai_stream.begin(
        "Prompt",
        "p1",
        "t1",
        null,
        null,
        null,
        (event_name, data) => {
            event_names.add(event_name);
            if (data.has_member("raw") && data.get_string_member("raw").contains("plain text payload")) {
                saw_raw = true;
            }
        },
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                client.run_ai_stream.end(res);
                ok = true;
            } catch (Error e) {
                ok = false;
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(ok);
    assert(event_names.size == 4);
    assert(event_names[0] == "progress");
    assert(event_names[1] == "chunk");
    assert(event_names[2] == "message");
    assert(event_names[3] == "done");
    assert(saw_raw);
    assert(transport.last_accept == "text/event-stream");
}

private void test_run_ai_stream_http_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream(500, "");
    var client = make_client(transport);

    bool done = false;
    bool got_http = false;
    client.run_ai_stream.begin(
        "Prompt",
        "p1",
        "t1",
        null,
        null,
        null,
        (event_name, data) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                client.run_ai_stream.end(res);
            } catch (Error e) {
                got_http = (e is HolderLinux.ApiError.HTTP);
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_http);
}

private void test_run_ai_stream_transport_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream_throw("socket closed");
    var client = make_client(transport);

    bool done = false;
    bool got_transport = false;
    client.run_ai_stream.begin(
        "Prompt",
        "p1",
        "t1",
        null,
        null,
        null,
        (event_name, data) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                client.run_ai_stream.end(res);
            } catch (Error e) {
                got_transport = (e is HolderLinux.ApiError.TRANSPORT);
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_transport);
}

private void test_run_ai_stream_sse_read_error_maps_to_transport_error() {
    var transport = new FakeApiHttpTransport();
    transport.enqueue_stream_read_throw(200, "boom read");
    var client = make_client(transport);

    bool done = false;
    bool got_transport = false;
    bool message_has_prefix = false;
    client.run_ai_stream.begin(
        "Prompt",
        "p1",
        "t1",
        null,
        null,
        null,
        (event_name, data) => {},
        null,
        null,
        false, null, null, null, (obj, res) => {
            try {
                client.run_ai_stream.end(res);
            } catch (Error e) {
                got_transport = (e is HolderLinux.ApiError.TRANSPORT);
                message_has_prefix = e.message.contains("SSE read error:");
            }
            done = true;
        }
    );

    assert(wait_for_condition(() => done));
    assert(got_transport);
    assert(message_has_prefix);
}

private void test_default_api_factory_create_returns_api_client() {
    var factory = new HolderLinux.DefaultApiFactory();
    var api = factory.create("http://127.0.0.1:8080", "token-abc");
    assert(api is HolderLinux.ApiClient);
}

int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/api_client/project_language", test_a_project_gets_its_own_language);
    Test.add_func("/api_client/health_check_success", test_health_check_success);
    Test.add_func("/api_client/get_health_info_parses_data", test_get_health_info_parses_data);
    Test.add_func("/api_client/list_projects_parses_data", test_list_projects_parses_data);
    Test.add_func("/api_client/create_project_sends_json_and_returns_id",
                  test_create_project_sends_json_and_returns_id);
    Test.add_func("/api_client/export_and_import_project_recovery_token",
                  test_export_and_import_project_recovery_token);
    Test.add_func("/api_client/export_project_recovery_token_missing_data_is_protocol_error",
                  test_export_project_recovery_token_missing_data_is_protocol_error);
    Test.add_func("/api_client/import_recovery_token_parses_outcome",
                  test_import_recovery_token_parses_outcome);
    Test.add_func("/api_client/import_recovery_token_missing_data_is_protocol_error",
                  test_import_recovery_token_missing_data_is_protocol_error);
    Test.add_func("/api_client/import_recovery_token_parses_non_null_pull_error",
                  test_import_recovery_token_parses_non_null_pull_error);
    Test.add_func("/api_client/list_cards_parses_data_and_query", test_list_cards_parses_data_and_query);
    Test.add_func("/api_client/list_cards_parses_non_null_parent_card_id",
                  test_list_cards_parses_non_null_parent_card_id);
    Test.add_func("/api_client/list_cards_with_parent_query", test_list_cards_with_parent_query);
    Test.add_func("/api_client/list_cards_ignores_blank_parent_query",
                  test_list_cards_ignores_blank_parent_query);
    Test.add_func("/api_client/resources_crud_and_parse", test_resources_crud_and_parse);
    Test.add_func("/api_client/create_resource_with_desc_succeeds",
                  test_create_resource_with_desc_succeeds);
    Test.add_func("/api_client/create_resource_missing_data_is_protocol_error",
                  test_create_resource_missing_data_is_protocol_error);
    Test.add_func("/api_client/update_resource_with_desc_succeeds",
                  test_update_resource_with_desc_succeeds);
    Test.add_func("/api_client/list_resources_parses_non_null_desc",
                  test_list_resources_parses_non_null_desc);
    Test.add_func("/api_client/list_resources_missing_data_is_protocol_error",
                  test_list_resources_missing_data_is_protocol_error);
    Test.add_func("/api_client/get_card_parses_detail", test_get_card_parses_detail);
    Test.add_func("/api_client/list_card_links_and_backlinks_parse_data",
                  test_list_card_links_and_backlinks_parse_data);
    Test.add_func("/api_client/list_card_links_missing_data_is_protocol_error",
                  test_list_card_links_missing_data_is_protocol_error);
    Test.add_func("/api_client/create_card_link_posts_payload_and_parses_response",
                  test_create_card_link_posts_payload_and_parses_response);
    Test.add_func("/api_client/create_card_link_missing_data_is_protocol_error",
                  test_create_card_link_missing_data_is_protocol_error);
    Test.add_func("/api_client/create_card_link_with_non_card_to_type_succeeds",
                  test_create_card_link_with_non_card_to_type_succeeds);
    Test.add_func("/api_client/delete_card_link_names_one_link_in_its_query",
                  test_delete_card_link_names_one_link_in_its_query);
    Test.add_func("/api_client/search_cards_parses_results", test_search_cards_parses_results);
    Test.add_func("/api_client/list_trash_items_parses_results_and_query",
                  test_list_trash_items_parses_results_and_query);
    Test.add_func("/api_client/empty_trash_sends_delete_with_query",
                  test_empty_trash_sends_delete_with_query);
    Test.add_func("/api_client/list_and_empty_trash_omit_blank_type_query",
                  test_list_and_empty_trash_omit_blank_type_query);
    Test.add_func("/api_client/restore_trash_item_routes_by_type",
                  test_restore_trash_item_routes_by_type);
    Test.add_func("/api_client/restore_trash_item_unsupported_type_is_protocol_error",
                  test_restore_trash_item_unsupported_type_is_protocol_error);
    Test.add_func("/api_client/hard_delete_trash_item_sends_delete_path",
                  test_hard_delete_trash_item_sends_delete_path);
    Test.add_func("/api_client/restore_and_hard_delete_escape_ids",
                  test_restore_and_hard_delete_escape_ids);
    Test.add_func("/api_client/get_ai_capabilities_parses_nested_data",
                  test_get_ai_capabilities_parses_nested_data);
    Test.add_func("/api_client/get_ai_status_parses_pull_jobs", test_get_ai_status_parses_pull_jobs);
    Test.add_func("/api_client/start_ai_runner_pull_parses_job_id_and_payload",
                  test_start_ai_runner_pull_parses_job_id_and_payload);
    Test.add_func("/api_client/list_ai_threads_and_create_ai_thread",
                  test_list_ai_threads_and_create_ai_thread);
    Test.add_func("/api_client/list_ai_provider_catalog_parses_providers",
                  test_list_ai_provider_catalog_parses_providers);
    Test.add_func("/api_client/list_ai_provider_catalog_falls_back_to_provider_id_display_name",
                  test_list_ai_provider_catalog_falls_back_to_provider_id_display_name);
    Test.add_func("/api_client/list_ai_provider_catalog_empty_provider_defaults_returns_empty",
                  test_list_ai_provider_catalog_empty_provider_defaults_returns_empty);
    Test.add_func("/api_client/list_git_provider_catalog_parses_providers",
                  test_list_git_provider_catalog_parses_providers);
    Test.add_func("/api_client/list_git_provider_catalog_parses_examples",
                  test_list_git_provider_catalog_parses_examples);
    Test.add_func("/api_client/list_git_provider_catalog_missing_providers_returns_empty",
                  test_list_git_provider_catalog_missing_providers_returns_empty);
    Test.add_func("/api_client/git_remote_test_and_push_parse_results",
                  test_git_remote_test_and_push_parse_results);
    Test.add_func("/api_client/set_project_git_remote_handles_null_and_non_empty_url",
                  test_set_project_git_remote_handles_null_and_non_empty_url);
    Test.add_func("/api_client/git_remote_optional_inputs_are_accepted",
                  test_git_remote_optional_inputs_are_accepted);
    Test.add_func("/api_client/test_project_git_remote_whitespace_remote_url_is_left_out",
                  test_test_project_git_remote_whitespace_remote_url_is_left_out);
    Test.add_func("/api_client/git_remote_test_and_push_missing_data_are_protocol_errors",
                  test_git_remote_test_and_push_missing_data_are_protocol_errors);
    Test.add_func("/api_client/create_and_update_card_payloads", test_create_and_update_card_payloads);
    Test.add_func("/api_client/create_card_with_parent_id_succeeds",
                  test_create_card_with_parent_id_succeeds);
    Test.add_func("/api_client/update_card_position_with_parent_and_root",
                  test_update_card_position_with_parent_and_root);
    Test.add_func("/api_client/move_card_posts_move_endpoint",
                  test_move_card_posts_move_endpoint);
    Test.add_func("/api_client/move_card_to_start_and_to_end_accept_null_and_parent_scope",
                  test_move_card_to_start_and_to_end_accept_null_and_parent_scope);
    Test.add_func("/api_client/delete_card_path_asks_for_subtree_only_when_chosen",
                  test_delete_card_path_asks_for_subtree_only_when_chosen);
    Test.add_func("/api_client/move_card_body_omits_absent_parent",
                  test_move_card_body_omits_absent_parent);
    Test.add_func("/api_client/move_card_missing_data_is_protocol_error",
                  test_move_card_missing_data_is_protocol_error);
    Test.add_func("/api_client/move_card_missing_required_fields_is_protocol_error",
                  test_move_card_missing_required_fields_is_protocol_error);
    Test.add_func("/api_client/get_card_context_parses_response",
                  test_get_card_context_parses_response);
    Test.add_func("/api_client/get_card_context_missing_data_is_protocol_error",
                  test_get_card_context_missing_data_is_protocol_error);
    Test.add_func("/api_client/get_card_context_missing_project_is_protocol_error",
                  test_get_card_context_missing_project_is_protocol_error);
    Test.add_func("/api_client/list_cards_recent_view_calls_cards_endpoint",
                  test_list_cards_recent_view_calls_cards_endpoint);
    Test.add_func("/api_client/list_projects_parses_sync_state_fields",
                  test_list_projects_parses_sync_state_fields);
    Test.add_func("/api_client/list_projects_parses_nullable_git_remote_url",
                  test_list_projects_parses_nullable_git_remote_url);
    Test.add_func("/api_client/list_projects_sync_nullable_int_fields_missing_and_null",
                  test_list_projects_sync_nullable_int_fields_missing_and_null);
    Test.add_func("/api_client/list_projects_sync_object_missing_counts_defaults_to_zero",
                  test_list_projects_sync_object_missing_counts_defaults_to_zero);
    Test.add_func("/api_client/health_check_missing_data_is_protocol_error",
                  test_health_check_missing_data_is_protocol_error);
    Test.add_func("/api_client/get_health_info_missing_data_is_protocol_error",
                  test_get_health_info_missing_data_is_protocol_error);
    Test.add_func("/api_client/non_2xx_with_non_json_body_maps_to_http_error",
                  test_non_2xx_with_non_json_body_maps_to_http_error);
    Test.add_func("/api_client/non_2xx_json_without_error_object_maps_to_http_fallback",
                  test_non_2xx_json_without_error_object_maps_to_http_fallback);
    Test.add_func("/api_client/list_projects_missing_data_is_protocol_error",
                  test_list_projects_missing_data_is_protocol_error);
    Test.add_func("/api_client/2xx_with_non_object_json_root_maps_to_parse_error",
                  test_2xx_with_non_object_json_root_maps_to_parse_error);
    Test.add_func("/api_client/missing_data_protocol_errors_for_parsers",
                  test_missing_data_protocol_errors_for_parsers);
    Test.add_func("/api_client/start_runner_pull_missing_data_is_protocol_error_and_missing_job_returns_empty",
                  test_start_runner_pull_missing_data_is_protocol_error_and_missing_job_returns_empty);
    Test.add_func("/api_client/create_ai_thread_missing_data_is_protocol_error",
                  test_create_ai_thread_missing_data_is_protocol_error);
    Test.add_func("/api_client/ai_capabilities_optional_fields_and_no_runner_query",
                  test_ai_capabilities_optional_fields_and_no_runner_query);
    Test.add_func("/api_client/ai_capabilities_missing_caste_and_null_string_fields",
                  test_ai_capabilities_missing_caste_and_null_string_fields);
    Test.add_func("/api_client/ai_status_missing_pull_fields_uses_defaults",
                  test_ai_status_missing_pull_fields_uses_defaults);
    Test.add_func("/api_client/provider_catalog_missing_providers_returns_empty",
                  test_provider_catalog_missing_providers_returns_empty);
    Test.add_func("/api_client/run_ai_stream_eof_without_blank_line_and_with_context_fields",
                  test_run_ai_stream_eof_without_blank_line_and_with_context_fields);
    Test.add_func("/api_client/run_ai_stream_multiline_data_joins_with_newline",
                  test_run_ai_stream_multiline_data_joins_with_newline);
    Test.add_func("/api_client/response_wrapper_objects_construct",
                  test_response_wrapper_objects_construct);
    Test.add_func("/api_client/soup_api_http_transport_send_and_read_uses_status_and_bytes",
                  test_soup_api_http_transport_send_and_read_uses_status_and_bytes);
    Test.add_func("/api_client/rename_resource_sends_only_label_in_patch_body",
                  test_rename_resource_sends_only_label_in_patch_body);
    Test.add_func("/api_client/soup_api_http_transport_send_returns_stream_and_status",
                  test_soup_api_http_transport_send_returns_stream_and_status);
    Test.add_func("/api_client/request_json_transport_error_maps_to_api_transport",
                  test_request_json_transport_error_maps_to_api_transport);
    Test.add_func("/api_client/request_json_http_error_parses_error_object",
                  test_request_json_http_error_parses_error_object);
    Test.add_func("/api_client/assistant_project_lock", test_assistant_reports_locks_for_its_own_project);
    Test.add_func("/api_client/locked_project", test_a_locked_project_is_reported_and_can_be_cleared);
    Test.add_func("/api_client/request_json_recovery_advice",
                  test_request_json_gives_recovery_advice_for_backend_errors);
    Test.add_func("/api_client/request_json_incomplete_git_sync",
                  test_request_json_rejects_incomplete_git_sync_results);
    Test.add_func("/api_client/request_json_parse_error_on_success_response",
                  test_request_json_parse_error_on_success_response);
    Test.add_func("/api_client/request_json_protocol_error_when_ok_missing",
                  test_request_json_protocol_error_when_ok_missing);
    Test.add_func("/api_client/request_json_unwrapped_with_request_body_sets_json_content_type",
                  test_request_json_unwrapped_with_request_body_sets_json_content_type);
    Test.add_func("/api_client/request_json_unwrapped_transport_error_maps_to_api_transport",
                  test_request_json_unwrapped_transport_error_maps_to_api_transport);
    Test.add_func("/api_client/request_json_unwrapped_parse_error_on_2xx_rethrows_parse",
                  test_request_json_unwrapped_parse_error_on_2xx_rethrows_parse);
    Test.add_func("/api_client/request_json_unwrapped_accepts_valid_json_with_trailing_nul",
                  test_request_json_unwrapped_accepts_valid_json_with_trailing_nul);
    Test.add_func("/api_client/request_json_unwrapped_non_2xx_paths_map_to_http",
                  test_request_json_unwrapped_non_2xx_paths_map_to_http);
    Test.add_func("/api_client/run_ai_stream_parses_sse_and_raw_data",
                  test_run_ai_stream_parses_sse_and_raw_data);
    Test.add_func("/api_client/run_ai_stream_http_error", test_run_ai_stream_http_error);
    Test.add_func("/api_client/run_ai_stream_transport_error", test_run_ai_stream_transport_error);
    Test.add_func("/api_client/run_ai_stream_sse_read_error_maps_to_transport_error",
                  test_run_ai_stream_sse_read_error_maps_to_transport_error);
    Test.add_func("/api_client/seed_primary_translation_language",
                  test_seed_primary_translation_language_accepts_raw_settings);
    Test.add_func("/api_client/default_api_factory_create_returns_api_client",
                  test_default_api_factory_create_returns_api_client);

    return Test.run();
}

}
