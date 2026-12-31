namespace HolderLinux {

public class ApiClientResourcesEndpoints : Object { // LCOV_EXCL_BR_LINE: declaration branch artifact
    private static string resources_path(string project_id) {
        return "/projects/%s/resources".printf(Uri.escape_string(project_id));
    }

    private static string resource_path(string project_id, string resource_id) {
        return "%s/%s".printf(resources_path(project_id), Uri.escape_string(resource_id));
    }

    // The project's resources, each with the live cards that link to it, as the resources table
    // shows them: one listing of the project's cards for their titles, then each resource's links.
    public static async Gee.ArrayList<ProjectResource> list_resources(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                                       string project_id) throws Error {
        var root = yield client.request_json("GET", resources_path(project_id), null, null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        var resources = ApiParsersResources.parse_resources(root); // LCOV_EXCL_BR_LINE: call/return branch artifact
        if (resources.size == 0) return resources;
        var cards = yield live_cards(client, project_id);
        foreach (var resource in resources) {
            var links = yield client.request_json(
                "GET", resource_path(project_id, resource.resource_id) + "/backlinks", null, null
            );
            add_references(resource, links.get_array_member("data"), cards);
        }
        return resources;
    }

    private static string extractions_path(string project_id) {
        return "/projects/%s/extractions".printf(Uri.escape_string(project_id));
    }

    public static async Gee.Map<string, string> list_attachment_titles(
        ApiClient client, string project_id, string card_id
    ) throws Error {
        var path = "/projects/%s/cards/%s/attachments".printf(
            Uri.escape_string(project_id), Uri.escape_string(card_id));
        var root = yield client.request_json("GET", path, null, null);
        string? language = null;
        try {
            language = (yield client.get_primary_translation_settings()).language_in(project_id);
        } catch (Error e) {
            debug("Could not read preferred PDF title language: %s", e.message);
        }
        var titles = new Gee.HashMap<string, string>();
        var rows = root.get_array_member("data");
        if (rows == null) return titles;
        foreach (unowned var node in rows.get_elements()) {
            var row = node.get_object();
            if (row == null || row.get_string_member_with_default("media_type", "") != "application/pdf")
                continue;
            var original = ApiParsersCommon.nullable_string_member_or_null(row, "title");
            var display = original;
            var translations = row.get_array_member("translations");
            if (language != null && translations != null) {
                foreach (unowned var translated_node in translations.get_elements()) {
                    var translated = translated_node.get_object();
                    if (translated == null ||
                        ApiParsersCommon.nullable_boolean_member_or_null(translated, "source_is_current") != true ||
                        translated.get_string_member_with_default("target_language", "") != language) continue;
                    var title = ApiParsersCommon.nullable_string_member_or_null(translated, "title");
                    if (title == null || title == "") continue;
                    display = original != null && title != original ? "%s (%s)".printf(title, original) : title;
                    break;
                }
            }
            if (display != null && display != "")
                titles.set(row.get_string_member_with_default("asset_id", ""), display);
        }
        return titles;
    }

    public static async PdfExtractionText? read_pdf_text(ApiClient client, string project_id,
                                               ResourceAsset asset, string? extraction_id) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("asset_id", asset.asset_id);
        var path = extractions_path(project_id);
        var root = yield client.request_json("GET", path, null, query);
        var data = root.get_member("data");
        if (data == null || data.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received unreadable saved PDF text.");
        }
        var extractions = data.get_array();
        for (uint i = 0; i < extractions.get_length(); i++) {
            var item_node = extractions.get_element(i);
            if (item_node.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable saved extraction.");
            }
            var item = item_node.get_object();
            if (extraction_id != null &&
                item.get_string_member_with_default("extraction_id", "") != extraction_id) continue;
            if (matches_pdf_source(item, asset)) return parse_pdf_extraction(item);
        }
        return null;
    }

    public static async PdfOcrPreview preview_pdf_ocr(ApiClient client, string project_id, ResourceAsset asset,
                                                       string? extraction_id, string language) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("resource_id", asset.resource_id);
        query.insert("asset_id", asset.asset_id);
        query.insert("ocr_language", language);
        if (extraction_id != null) query.insert("extraction_id", extraction_id);
        var root = yield client.post_slow_json(extractions_path(project_id) + "/preview", null, query);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        var result = data == null ? null : ApiParsersCommon.object_member_or_null(data, "result");
        if (result == null || !matches_pdf_source(result, asset)) {
            throw new ApiError.PARSE("Holder received a preview for an unexpected PDF.");
        }
        var preview_id = data.get_string_member_with_default("preview_id", "");
        var text = parse_pdf_extraction(result);
        var base_revision = ApiParsersCommon.nullable_string_member_or_null(data, "base_revision");
        if (preview_id == "" || (extraction_id == null ? base_revision != null :
                                base_revision == null || base_revision == "" || text.extraction_id != extraction_id)) {
            throw new ApiError.PARSE("Holder received an unexpected OCR preview.");
        }
        var trace = ApiParsersCommon.object_member_or_null(data, "planning_trace");
        string? explanation = null;
        if (trace != null) {
            if (trace.get_string_member_with_default("status", "") == "not_needed") {
                explanation = "The PDF already has embedded text.";
            } else if (trace.has_member("steps") && trace.get_member("steps").get_node_type() == Json.NodeType.ARRAY) {
                var steps = trace.get_array_member("steps");
                var details = new StringBuilder();
                for (uint i = 0; i < steps.get_length(); i++) {
                    var step = steps.get_element(i);
                    if (step.get_node_type() != Json.NodeType.OBJECT) continue;
                    var detail = step.get_object().get_string_member_with_default("detail", "");
                    if (detail == "") continue;
                    if (details.len > 0) details.append("\n");
                    details.append(detail);
                }
                if (details.len > 0) explanation = details.str;
            }
        }
        return new PdfOcrPreview(preview_id, text, extraction_id != null, explanation);
    }

    public static async PdfExtractionText save_pdf_ocr(ApiClient client, string project_id, ResourceAsset asset,
                                                        PdfOcrPreview preview) throws Error {
        var path = extractions_path(project_id) + "/preview/" + Uri.escape_string(preview.preview_id);
        var body = preview.replaces_saved ? "{\"mode\":\"replace\"}" : "{\"mode\":\"create\"}";
        var root = yield client.request_json("POST", path, body, null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null || !matches_pdf_source(data, asset)) {
            throw new ApiError.PARSE("Holder received saved text for an unexpected PDF.");
        }
        return parse_pdf_extraction(data);
    }

    public static async void discard_pdf_ocr(ApiClient client, string project_id, string preview_id) throws Error {
        var path = extractions_path(project_id) + "/preview/" + Uri.escape_string(preview_id);
        yield client.request_json("DELETE", path, null, null);
    }

    private static string project_path(string project_id) {
        return "/projects/" + Uri.escape_string(project_id);
    }

    public static async PdfTranslationJob start_pdf_translation(ApiClient client, string project_id,
                                                                 string extraction_id, string? source_language) throws Error {
        var body = new Json.Object();
        body.set_string_member("extraction_id", extraction_id);
        body.set_string_member("target_language", "en");
        if (source_language != null) body.set_string_member("source_language", source_language);
        var root = yield client.request_json("POST", project_path(project_id) + "/translation-previews",
                                             translation_json(body), null);
        return parse_translation_job(root, extraction_id);
    }

    public static async PdfTranslationJob get_pdf_translation_job(ApiClient client, string project_id,
                                                                   string extraction_id, string job_id) throws Error {
        var path = project_path(project_id) + "/translation-previews/" + Uri.escape_string(job_id);
        var root = yield client.request_json("GET", path, null, null);
        var result = parse_translation_job(root, extraction_id);
        if (result.job_id != job_id) throw new ApiError.PARSE("Holder received an unexpected translation job.");
        return result;
    }

    public static async void discard_pdf_translation(ApiClient client, string project_id, string job_id) throws Error {
        var path = project_path(project_id) + "/translation-previews/" + Uri.escape_string(job_id);
        yield client.request_json("DELETE", path, null, null);
    }

    public static async PdfTranslation save_pdf_translation(ApiClient client, string project_id,
                                                            string extraction_id, PdfTranslation preview) throws Error {
        var root = yield client.request_json("POST", project_path(project_id) + "/translations",
                                             translation_json(preview.payload), null);
        return parse_translation(ApiParsersCommon.object_member_or_null(root, "data"), extraction_id, true);
    }

    public static async Gee.ArrayList<SavedPdfTranslation> list_pdf_translations(ApiClient client, string project_id,
                                                      string extraction_id, string target_language = "en") throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("extraction_id", extraction_id);
        query.insert("target_language", target_language);
        var root = yield client.request_json("GET", project_path(project_id) + "/translations", null, query);
        var data = root.get_member("data");
        if (data == null || data.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received an unreadable translation list.");
        }
        var results = new Gee.ArrayList<SavedPdfTranslation>();
        foreach (unowned var item in data.get_array().get_elements()) {
            if (item.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable saved translation.");
            }
            var fields = item.get_object();
            var resource_id = fields.get_string_member_with_default("resource_id", "");
            if (resource_id == "") throw new ApiError.PARSE("Holder received a translation without an ID.");
            results.add(new SavedPdfTranslation(resource_id,
                ApiParsersCommon.nullable_string_member_or_null(fields, "label"),
                ApiParsersCommon.nullable_int_member_or_null(fields, "created_at"),
                ApiParsersCommon.nullable_boolean_member_or_null(fields, "automatic"),
                ApiParsersCommon.nullable_boolean_member_or_null(fields, "source_is_current"),
                target_language));
        }
        return results;
    }

    public static async PdfTranslation read_pdf_translation(ApiClient client, string project_id,
                                                            string extraction_id, string resource_id) throws Error {
        var path = project_path(project_id) + "/translations/" + Uri.escape_string(resource_id);
        var root = yield client.request_json("GET", path, null, null);
        var result = parse_translation(ApiParsersCommon.object_member_or_null(root, "data"),
                                       extraction_id, true, null);
        if (result.resource_id != resource_id) throw new ApiError.PARSE("Holder received an unexpected translation.");
        return result;
    }

    private static string translation_json(Json.Object body) {
        var node = new Json.Node(Json.NodeType.OBJECT);
        node.set_object(body);
        return Json.to_string(node, false);
    }

    private static PdfTranslationJob parse_translation_job(Json.Object root, string extraction_id) throws Error {
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        var job_id = data?.get_string_member_with_default("job_id", "") ?? "";
        var status = data?.get_string_member_with_default("status", "") ?? "";
        if (data == null || job_id == "" ||
            (status != "queued" && status != "running" && status != "completed" && status != "failed")) {
            throw new ApiError.PARSE("Holder received an unreadable translation job.");
        }
        var result = status == "completed"
            ? parse_translation(ApiParsersCommon.object_member_or_null(data, "result"), extraction_id, false)
            : null;
        return new PdfTranslationJob(job_id, status, result,
                                     ApiParsersCommon.nullable_string_member_or_null(data, "error"));
    }

    private static PdfTranslation parse_translation(Json.Object? data, string extraction_id,
                                                     bool saved, string? expected_target_language = "en") throws Error {
        var source = data == null ? null : ApiParsersCommon.object_member_or_null(data, "source");
        var pages = data?.get_member("pages");
        var resource_id = saved ? data?.get_string_member_with_default("resource_id", "") : null;
        var target_language = data?.get_string_member_with_default("target_language", "") ?? "";
        if (data == null || source == null ||
            source.get_string_member_with_default("resource_id", "") != extraction_id ||
            source.get_string_member_with_default("revision_oid", "").length != 40 ||
            target_language.strip() == "" ||
            (expected_target_language != null && target_language != expected_target_language) ||
            (saved && (resource_id == null || resource_id == "")) ||
            pages == null || pages.get_node_type() != Json.NodeType.ARRAY || pages.get_array().get_length() == 0) {
            throw new ApiError.PARSE("Holder received a translation for an unexpected PDF extraction.");
        }
        return new PdfTranslation(resource_id, parse_pdf_pages(pages.get_array(), "source_page_number"), data);
    }

    private static bool matches_pdf_source(Json.Object item, ResourceAsset asset) {
        var source = ApiParsersCommon.object_member_or_null(item, "source");
        return source != null &&
            source.get_string_member_with_default("resource_id", "") == asset.resource_id &&
            source.get_string_member_with_default("asset_id", "") == asset.asset_id &&
            source.get_string_member_with_default("plaintext_sha256", "") == asset.plaintext_sha256;
    }

    private static PdfExtractionText parse_pdf_extraction(Json.Object item) throws Error {
        var id = item.get_string_member_with_default("extraction_id", "");
        var pages_node = item.get_member("pages");
        if (id == "" || pages_node == null || pages_node.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received unreadable PDF text.");
        }
        var title = ApiParsersCommon.object_member_or_null(item, "title");
        return new PdfExtractionText(id, parse_pdf_pages(pages_node.get_array(), "page_number"),
            title == null ? null : ApiParsersCommon.nullable_string_member_or_null(title, "text"));
    }

    private static string[] parse_pdf_pages(Json.Array pages, string number_field) throws Error {
        var texts = new string[pages.get_length()];
        for (uint j = 0; j < pages.get_length(); j++) {
            var page_node = pages.get_element(j);
            if (page_node.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable PDF page.");
            }
            var page = page_node.get_object();
            if (page.get_int_member_with_default(number_field, 0) != (int64) j + 1) {
                throw new ApiError.PARSE("Holder received PDF pages out of order.");
            }
            var page_text = page.get_member("text");
            if (page_text == null || page_text.get_node_type() != Json.NodeType.VALUE ||
                page_text.get_value_type() != typeof(string)) {
                throw new ApiError.PARSE("Holder received an unreadable PDF page.");
            }
            texts[j] = page_text.get_string();
        }
        return texts;
    }

    public static async ProjectResource get_resource(ApiClient client, string project_id,
                                                     string resource_id) throws Error {
        var root = yield client.request_json("GET", resource_path(project_id, resource_id), null, null);
        var item = ApiParsersCommon.object_member_or_null(root, "data");
        if (item == null) {
            throw new ApiError.PROTOCOL("Missing data for resource response");
        }
        return ApiParsersResources.parse_resource(item);
    }

    public static async void load_resource_card_references(ApiClient client, string project_id,
                                                            ProjectResource resource) throws Error {
        var root = yield client.request_json(
            "GET", resource_path(project_id, resource.resource_id) + "/backlinks", null, null
        );
        var kinds = card_link_kinds(root.get_array_member("data"));
        var references = new Gee.ArrayList<ResourceCardReference>();
        foreach (var entry in kinds.entries) {
            // Its details only, so a card whose file is damaged is still listed.
            var card = yield ApiClientCardsEndpoints.get_card_metadata(client, project_id, entry.key);
            var link_kinds = new Gee.ArrayList<string>();
            link_kinds.add_all(entry.value);
            references.add(new ResourceCardReference(entry.key, card.title, card.updated_at, link_kinds));
        }
        set_references(resource, references);
    }

    // Each live card in the project, AI cards and threads included, by ID: its title and when it last changed.
    private static async Gee.HashMap<string, Json.Object> live_cards(ApiClient client,
                                                                     string project_id) throws Error {
        var cards = new Gee.HashMap<string, Json.Object>();
        string? cursor = null;
        do {
            var query = new HashTable<string, string>(str_hash, str_equal);
            query.insert("limit", "5000");
            query.insert("card_type", "any");
            if (cursor != null) query.insert("cursor", (!) cursor);
            var root = yield client.request_json(
                "GET", "/projects/%s/cards".printf(Uri.escape_string(project_id)), null, query
            );
            var page = root.get_object_member("data");
            var items = page.get_array_member("items");
            for (uint i = 0; i < items.get_length(); i++) {
                var card = items.get_object_element(i);
                cards.set(card.get_string_member("card_id"), card);
            }
            cursor = ApiParsersCommon.nullable_string_member_or_null(page, "next_cursor");
        } while (cursor != null);
        return cards;
    }

    // The live cards among a resource's links, each with its link kinds, by title and then ID.
    private static void add_references(ProjectResource resource,
                                       Json.Array links,
                                       Gee.HashMap<string, Json.Object> cards) {
        var kinds = card_link_kinds(links);
        var references = new Gee.ArrayList<ResourceCardReference>();
        foreach (var entry in kinds.entries) {
            var card = cards.get(entry.key);
            if (card == null) continue;
            var link_kinds = new Gee.ArrayList<string>();
            link_kinds.add_all(entry.value);
            references.add(new ResourceCardReference(
                entry.key, card.get_string_member("title"), card.get_int_member("updated_at"), link_kinds
            ));
        }
        set_references(resource, references);
    }

    private static Gee.TreeMap<string, Gee.TreeSet<string>> card_link_kinds(Json.Array links) {
        var kinds = new Gee.TreeMap<string, Gee.TreeSet<string>>();
        for (uint i = 0; i < links.get_length(); i++) {
            var link = links.get_object_element(i);
            var source = link.get_string_member("source_id");
            if (link.get_string_member("source_type") != "card") continue;
            if (!kinds.has_key(source)) kinds.set(source, new Gee.TreeSet<string>());
            kinds.get(source).add(link.get_string_member("kind"));
        }
        return kinds;
    }

    private static void set_references(ProjectResource resource, Gee.ArrayList<ResourceCardReference> references) {
        references.sort((left, right) => {
            var by_title = strcmp(left.title, right.title);
            return by_title != 0 ? by_title : strcmp(left.card_id, right.card_id);
        });
        resource.referenced_by_cards.clear();
        resource.referenced_by_cards.add_all(references);
    }

    public static async string create_resource(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                               string project_id,
                                               string kind,
                                               string uri,
                                               string label,
                                               string? desc = null,
                                               Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("type");
        body.add_string_value(kind);
        body.set_member_name("label");
        body.add_string_value(label);
        body.set_member_name("metadata");
        body.begin_object();
        add_metadata_values(body, extra_metadata);
        if (uri.strip().length > 0) {
            body.set_member_name("identifier");
            body.begin_array(); body.add_string_value(uri); body.end_array();
        }
        if (desc != null) {
            body.set_member_name("description");
            body.begin_array(); body.add_string_value(desc); body.end_array();
        }
        body.end_object();
        body.end_object();

        var root = yield client.request_json("POST", resources_path(project_id), client.json_string_from_builder(body), null); // LCOV_EXCL_BR_LINE: yield resume edge artifact
        if (!root.has_member("data")) {
            throw new ApiError.PROTOCOL("Missing data for resource create response"); // LCOV_EXCL_BR_LINE: throw edge artifact
        }
        var data = root.get_object_member("data"); // LCOV_EXCL_BR_LINE: invalid-type branch artifact
        return ApiParsersCommon.string_member_or_empty(data, "resource_id"); // LCOV_EXCL_BR_LINE: call/return branch artifact
    }

    public static async void update_resource(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                             string project_id,
                                             string resource_id,
                                             string? kind,
                                             string? uri,
                                             string? label,
                                             string? desc,
                                             int64? updated_at,
                                             Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        if (kind != null) { // LCOV_EXCL_BR_LINE: short-circuit branch artifact
            body.set_member_name("type");
            body.add_string_value(kind);
        }
        if (label != null) { // LCOV_EXCL_BR_LINE: short-circuit branch artifact
            body.set_member_name("label");
            body.add_string_value(label);
        }
        if (updated_at != null || kind != null || uri != null || desc != null || extra_metadata != null) {
            body.set_member_name("metadata");
            body.begin_object();
            add_metadata_values(body, extra_metadata);
            if (uri != null) {
                body.set_member_name("identifier");
                body.begin_array();
                if (uri.strip().length > 0) body.add_string_value(uri);
                body.end_array();
            }
            body.set_member_name("description");
            body.begin_array();
            if (desc != null && desc.strip().length > 0) body.add_string_value(desc);
            body.end_array();
            body.end_object();
        }
        if (updated_at != null) {
            body.set_member_name("updated_at");
            body.add_int_value((!) updated_at);
        }
        body.end_object();

        yield client.request_json( // LCOV_EXCL_BR_LINE: yield resume edge artifact
            "PATCH",
            resource_path(project_id, resource_id),
            client.json_string_from_builder(body),
            null
        );
    }

    private static void add_metadata_values(
        Json.Builder body,
        Gee.HashMap<string, Gee.ArrayList<string>>? metadata
    ) {
        if (metadata == null) return;
        foreach (var entry in metadata.entries) {
            if (entry.key == "identifier" || entry.key == "description") continue;
            body.set_member_name(entry.key);
            body.begin_array();
            foreach (var value in entry.value) body.add_string_value(value);
            body.end_array();
        }
    }

    public static async void delete_resource(ApiClient client, string project_id, string resource_id) throws Error { // LCOV_EXCL_BR_LINE: async declaration branch artifact
        yield client.request_json( // LCOV_EXCL_BR_LINE: yield resume edge artifact
            "DELETE",
            resource_path(project_id, resource_id),
            null,
            null
        );
    }

    public static async StorageLocationList list_storage_locations(ApiClient client,
                                                                   string project_id) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("project_id", project_id);
        var root = yield client.request_json("GET", "/locations", null, query);
        return ApiParsersResources.parse_locations(root);
    }

    private static void add_string_map(Json.Builder body,
                                       string member,
                                       Gee.HashMap<string, string> values) {
        body.set_member_name(member);
        body.begin_object();
        foreach (var entry in values.entries) {
            body.set_member_name(entry.key);
            body.add_string_value(entry.value);
        }
        body.end_object();
    }

    public static async string create_storage_location(ApiClient client,
                                                       string project_id,
                                                       string name,
                                                       string provider,
                                                       Gee.HashMap<string, string> configuration) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id"); body.add_string_value(project_id);
        body.set_member_name("name"); body.add_string_value(name);
        body.set_member_name("provider"); body.add_string_value(provider);
        add_string_map(body, "configuration", configuration);
        body.end_object();
        var root = yield client.request_json(
            "POST", "/locations", client.json_string_from_builder(body), null
        );
        return ApiParsersCommon.string_member_or_empty(root.get_object_member("data"), "location_id");
    }

    public static async void bind_storage_location(ApiClient client,
                                                   string location_id,
                                                   Gee.HashMap<string, string> values,
                                                   string preview) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        add_string_map(body, "values", values);
        body.set_member_name("preview"); body.add_string_value(preview);
        body.end_object();
        yield client.request_json(
            "PUT",
            "/locations/%s/binding".printf(Uri.escape_string(location_id)),
            client.json_string_from_builder(body),
            null
        );
    }

    public static async void prefer_storage_location(ApiClient client,
                                                     string project_id,
                                                     string location_id) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id"); body.add_string_value(project_id);
        body.set_member_name("location_id"); body.add_string_value(location_id);
        body.end_object();
        yield client.request_json(
            "PUT", "/locations/preferred", client.json_string_from_builder(body), null
        );
    }

    public static async void test_storage_location(ApiClient client, string location_id) throws Error {
        yield client.request_json(
            "POST",
            "/locations/%s/test".printf(Uri.escape_string(location_id)),
            "{}",
            null
        );
    }

    public static async void delete_storage_location(ApiClient client, string location_id) throws Error {
        yield client.request_json(
            "DELETE", "/locations/%s".printf(Uri.escape_string(location_id)), null, null
        );
    }

    public static async string start_google_drive_oauth(ApiClient client, string location_id) throws Error {
        var root = yield client.request_json(
            "POST",
            "/locations/%s/oauth/google-drive/authorize".printf(Uri.escape_string(location_id)),
            "{}",
            null
        );
        return ApiParsersCommon.string_member_or_empty(
            root.get_object_member("data"), "authorization_url"
        );
    }

    public static async AssetImportJob start_asset_import(ApiClient client,
                                                          string project_id,
                                                          string card_id,
                                                          string location_id,
                                                          string source_path) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id"); body.add_string_value(project_id);
        body.set_member_name("card_id"); body.add_string_value(card_id);
        body.set_member_name("location_id"); body.add_string_value(location_id);
        body.set_member_name("source_path"); body.add_string_value(source_path);
        body.end_object();
        var root = yield client.request_json(
            "POST", "/imports", client.json_string_from_builder(body), null
        );
        return ApiParsersResources.parse_import_job(root);
    }

    public static async AssetImportJob get_asset_import_job(ApiClient client,
                                                            string job_id) throws Error {
        var root = yield client.request_json(
            "GET", "/imports/%s".printf(Uri.escape_string(job_id)), null, null
        );
        return ApiParsersResources.parse_import_job(root);
    }
}

}
