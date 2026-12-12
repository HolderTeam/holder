namespace HolderLinux {

internal class SearchController : Object {
    private MainController owner; // LCOV_EXCL_LINE: field declaration-only coverage artifact
    private uint search_serial;

    public SearchController(MainController owner) {
        this.owner = owner;
    }

    public async void run_search() {
        var api = owner.api;
        var project = owner.current_project;
        var serial = ++search_serial;
        if (api == null) {
            return;
        }
        if (project == null) {
            owner.error_reported("Search unavailable", "No project selected.");
            return;
        }

        var query_text = owner.search_text.get_text().strip();
        if (query_text.length == 0) {
            clear_search_results();
            owner.show_editor_requested();
            return;
        }

        owner.emit_activity(
            "intent.search.activate",
            "Search activated: %s".printf(query_text),
            owner.selected_project_id(),
            owner.selected_card_id()
        );
        owner.status_changed("Searching for \"%s\"...".printf(query_text));
        try {
            // FTS5 needs punctuation such as the hyphen in cross-references quoted.
            // Leave explicit quoted phrases and query operators alone.
            var punctuation = new Regex("\"(?:[^\"]|\"\")*\"|[\\p{L}\\p{N}_]+(?:[-'’][\\p{L}\\p{N}_]+)+");
            var query = punctuation.replace_eval(query_text, -1, 0, 0, (match, output) => {
                var word = match.fetch(0);
                output.append(word.has_prefix("\"") ? word : "\"%s\"".printf(word));
                return false;
            });
            var results = yield api.search_cards(project.project_id, query);
            if (!is_current_search(serial, api, project.project_id, query_text)) return;
            owner.replace_search_results(results);
            owner.search_summary_changed("%d result(s) for \"%s\"".printf(results.size, query_text));
            owner.show_search_requested();
            var pdf_search = api as IPdfPageSearchApi;
            if (pdf_search != null) {
                try {
                    var pages = yield pdf_search.search_pdf_pages(project.project_id, query);
                    if (!is_current_search(serial, api, project.project_id, query_text)) return;
                    var phrase = literal_pdf_phrase(query);
                    foreach (var match in pages) {
                        match.highlight_phrase = match.translation_id == null ? phrase : null;
                        owner.search_store.append(match);
                    }
                    owner.search_summary_changed(
                        "%d result(s) for \"%s\"".printf(results.size + pages.size, query_text)
                    );
                } catch (Error e) {
                    if (is_current_search(serial, api, project.project_id, query_text)) {
                        owner.status_changed("PDF search unavailable. " + e.message);
                    }
                    return;
                }
            }
            owner.status_changed("Search complete");
        } catch (Error e) {
            if (is_current_search(serial, api, project.project_id, query_text)) {
                owner.error_reported("Search failed", e.message);
            }
        }
    }

    // Poppler locates a single literal phrase. FTS operators and prefix queries have
    // different matching rules and still use the normal page jump and snippet.
    private static string? literal_pdf_phrase(string query) {
        if (query.length > 256) return null;
        var quoted = query.length >= 2 && query.has_prefix("\"") && query.has_suffix("\"");
        var phrase = quoted ? query.substring(1, query.length - 2) : query;
        var word = "[\\p{L}\\p{N}_][\\p{L}\\p{M}\\p{N}_]*";
        var pattern = quoted ? "^" + word + "(?:[ '’\\-]" + word + ")*$" : "^" + word + "$";
        return Regex.match_simple(pattern, phrase) ? phrase : null;
    }

    private bool is_current_search(uint serial, IHolderApi api, string project_id, string text) {
        return serial == search_serial && owner.api == api &&
            owner.current_project?.project_id == project_id && owner.search_text.get_text().strip() == text;
    }

    public void schedule_search() {
        if (owner.search_debounce_id != 0) {
            owner.scheduler.cancel(owner.search_debounce_id);
        }
        owner.search_debounce_id = owner.scheduler.schedule_once(300, () => {
            owner.search_debounce_id = 0;
            run_search.begin();
            return Source.REMOVE;
        });
    }

    public void cancel_pending_search() {
        if (owner.search_debounce_id == 0) {
            return;
        }
        owner.scheduler.cancel(owner.search_debounce_id);
        owner.search_debounce_id = 0;
    }

    public void invalidate_search() {
        cancel_pending_search();
        search_serial++;
    }

    public void clear_search_results() {
        invalidate_search();
        owner.search_store.remove_all();
        owner.search_summary_changed("Search results will appear here.");
    }

    public async string? prepare_search_result_card_at(uint position) {
        var item = owner.search_store.get_item(position) as SearchCardResult;
        if (item == null || item is SearchPdfResult) {
            return null;
        }

        if (owner.has_card_summary(item.card_id)) {
            return item.card_id;
        }

        if (!(yield owner.reload_selected_project_cards_data())) {
            return null;
        }
        if (owner.has_card_summary(item.card_id)) {
            return item.card_id;
        }

        return null;
    }
}

}
