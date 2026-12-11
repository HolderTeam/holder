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
        var root = yield client.request_json("GET", "/search/pdf-document-pages", null, query, "/search/pdf-pages");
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
            results.add(new SearchPdfResult(
                resource_id, asset_id, filename != "" ? filename : item.get_string_member("label"),
                (int) number, item.get_string_member("snippet"), item.get_double_member("rank"),
                extraction_id, page_hash, translation_id, attachment_hash
            ));
        }
        return results;
    }
}

}
