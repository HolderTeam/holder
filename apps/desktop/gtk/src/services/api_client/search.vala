namespace HolderLinux {

public class ApiClientSearchEndpoints : Object { // LCOV_EXCL_BR_LINE: declaration branch artifact
    public static async Gee.ArrayList<SearchCardResult> search_cards(ApiClient client, // LCOV_EXCL_BR_LINE: async declaration branch artifact
                                                                      string project_id,
                                                                      string query_text,
                                                                      int limit = 30) throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("project_id", project_id);
        query.insert("q", query_text);
        query.insert("limit", limit.to_string());
        var root = yield client.request_json("GET", "/search/cards", null, query); // LCOV_EXCL_BR_LINE: yield/invoke branch artifact
        return ApiParsersSearch.parse_search_cards(root); // LCOV_EXCL_BR_LINE: call/return branch artifact
    }

    public static async Gee.ArrayList<SearchPdfResult> search_pdf_pages(ApiClient client,
                                                                       string project_id,
                                                                       string query_text) throws Error {
        const int limit = 30;
        var results = new Gee.ArrayList<SearchPdfResult>();
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("project_id", project_id);
        query.insert("q", query_text);
        query.insert("limit", limit.to_string());
        var root = yield client.request_json("GET", "/search/pdf-pages", null, query);
        var data = root.get_member("data");
        if (data == null || data.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received unreadable PDF search results.");
        }
        var items = data.get_array();
        for (uint i = 0; i < items.get_length(); i++) {
            var node = items.get_element(i);
            if (node.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable PDF search result.");
            }
            var item = node.get_object();
            var page = ApiParsersCommon.object_member_or_null(item, "pdf_page");
            if (page == null) {
                throw new ApiError.PARSE("Holder received a PDF search result without its page.");
            }
            var resource_id = item.get_string_member_with_default("resource_id", "");
            var asset_id = page.get_string_member_with_default("asset_id", "");
            var extraction_id = item.get_string_member_with_default("extraction_id", "");
            var page_hash = item.get_string_member_with_default("page_text_sha256", "");
            var translation_id = ApiParsersCommon.nullable_string_member_or_null(item, "translation_id");
            var attachment_hash = ApiParsersCommon.nullable_string_member_or_null(item, "attachment_sha256");
            var number = page.get_int_member_with_default("page_number", 0);
            if (resource_id == "" || asset_id == "" || extraction_id == "" || page_hash.length != 64 ||
                number < 1 || number > int.MAX ||
                (translation_id != null && (translation_id == "" || attachment_hash?.length != 64))) {
                throw new ApiError.PARSE("Holder received an invalid PDF search result.");
            }
            var filename = page.get_string_member_with_default("filename", "");
            var snippet = item.get_string_member("snippet");
            var hit = new SearchPdfResult(
                resource_id, asset_id, filename != "" ? filename : item.get_string_member("label"),
                (int) number, snippet, item.get_double_member("rank"),
                extraction_id, page_hash, translation_id, attachment_hash
            );
            hit.snippet_ranges = parse_pdf_search_ranges(item, "snippet_ranges");
            foreach (var range in hit.snippet_ranges) {
                if (!range.fits_utf8(snippet))
                    throw new ApiError.PARSE("Holder received a match outside the PDF snippet.");
            }
            hit.page_match_ranges = parse_pdf_search_ranges(item, "page_match_ranges");
            results.add(hit);
        }
        return results;
    }

    public static async CardSuggestions suggest_card_connections(ApiClient client,
                                                                string project_id,
                                                                string card_id,
                                                                string? language,
                                                                int limit) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id");
        body.add_string_value(project_id);
        body.set_member_name("card_id");
        body.add_string_value(card_id);
        body.set_member_name("language");
        if (language != null) {
            body.add_string_value((!) language);
        } else {
            body.add_null_value();
        }
        body.set_member_name("limit");
        body.add_int_value(limit);
        body.end_object();
        var root = yield client.request_json(
            "POST", "/search/card-connections", client.json_string_from_builder(body), null
        );
        return parse_card_suggestions(root, project_id);
    }

    // The suggested cards are in [project_id], the card's own project.
    internal static CardSuggestions parse_card_suggestions(Json.Object root, string project_id) throws Error {
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) {
            throw new ApiError.PARSE("Holder received unreadable suggestions.");
        }
        var result = new CardSuggestions();
        result.complete = data.get_boolean_member_with_default("complete", false);
        foreach (var item in suggestion_items((!) data, "tags")) {
            var tag = item.get_string_member_with_default("tag", "");
            if (tag == "") {
                throw new ApiError.PARSE("Holder received a suggested tag without its tag.");
            }
            var suggestion = new SuggestedTag(tag);
            suggestion.title = parse_spans(item, "title");
            suggestion.body = parse_spans(item, "body");
            suggestion.similar_cards = suggestion_items(item, "similar_cards").size;
            result.tags.add(suggestion);
        }
        foreach (var item in suggestion_items((!) data, "links")) {
            var card = ApiParsersCommon.object_member_or_null(item, "card");
            var card_id = card != null ? ((!) card).get_string_member_with_default("card_id", "") : "";
            if (card_id == "") {
                throw new ApiError.PARSE("Holder received a suggested link without its card.");
            }
            var summary = new CardSummary(
                card_id, project_id, ((!) card).get_string_member_with_default("title", ""), "", 0.0, null,
                ((!) card).get_int_member_with_default("created_at", 0),
                ((!) card).get_int_member_with_default("updated_at", 0)
            );
            var suggestion = new SuggestedLink(summary, item.get_boolean_member_with_default("ambiguous", false));
            suggestion.title = parse_spans(item, "title");
            suggestion.body = parse_spans(item, "body");
            result.links.add(suggestion);
        }
        return result;
    }

    private static Gee.ArrayList<Json.Object> suggestion_items(Json.Object data, string field) throws Error {
        var node = data.get_member(field);
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received unreadable suggestions.");
        }
        var items = new Gee.ArrayList<Json.Object>();
        var array = node.get_array();
        for (uint i = 0; i < array.get_length(); i++) {
            var element = array.get_element(i);
            if (element.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable suggestion.");
            }
            items.add(element.get_object());
        }
        return items;
    }

    private static PdfSearchRange[] parse_spans(Json.Object item, string field) throws Error {
        var node = item.get_member(field);
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received a suggestion without where it was found.");
        }
        var items = node.get_array();
        var spans = new PdfSearchRange[items.get_length()];
        for (uint i = 0; i < items.get_length(); i++) {
            var value = items.get_element(i);
            if (value.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an invalid suggestion span.");
            }
            var span = value.get_object();
            var start = span.get_int_member_with_default("start", -1);
            var end = span.get_int_member_with_default("end", -1);
            if (start < 0 || end <= start || end > int.MAX) {
                throw new ApiError.PARSE("Holder received an invalid suggestion span.");
            }
            spans[i] = {(int) start, (int) end};
        }
        return spans;
    }

    private static PdfSearchRange[] parse_pdf_search_ranges(Json.Object item, string field) throws Error {
        var node = item.get_member(field);
        if (node == null || node.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received unreadable PDF search matches.");
        }
        var items = node.get_array();
        var ranges = new PdfSearchRange[items.get_length()];
        int64 previous_end = 0;
        for (uint i = 0; i < items.get_length(); i++) {
            var value = items.get_element(i);
            if (value.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an invalid PDF search match.");
            }
            var range = value.get_object();
            var start = range.get_int_member_with_default("start_byte", -1);
            var end = range.get_int_member_with_default("end_byte", -1);
            if (start < previous_end || end <= start || end > int.MAX) {
                throw new ApiError.PARSE("Holder received an invalid PDF search match.");
            }
            ranges[i] = {(int) start, (int) end};
            previous_end = end;
        }
        return ranges;
    }
}

}
