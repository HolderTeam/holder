using GLib;

namespace HolderLinuxTests {

private HolderLinux.PdfSearchRange span_of(string text, string words) {
    var start = text.index_of(words);
    return {start, start + words.length};
}

private void test_excerpt_finds_the_match_by_utf8_bytes() {
    var text = "Café notes: the quartz garden.";
    var excerpt = HolderLinux.CardSuggestionsPresenter.excerpt(text, span_of(text, "quartz garden"));
    assert(excerpt != null);
    assert(excerpt.before == "Café notes: the ");
    assert(excerpt.match == "quartz garden");
    assert(excerpt.after == ".");
    assert(excerpt.to_plain() == text);
    var bold = excerpt.bold_match().get_attributes();
    assert(bold.length() == 1);
    assert(bold.data.start_index == "Café notes: the ".length && bold.data.end_index == text.length - 1);
}

private void test_excerpt_is_cut_between_words_on_one_line() {
    var text = "one two three four five\nsix seven EIGHT nine ten eleven twelve";
    var excerpt = HolderLinux.CardSuggestionsPresenter.excerpt(text, span_of(text, "EIGHT"), 12);
    assert(excerpt != null);
    assert(excerpt.before == "six seven ");
    assert(excerpt.after == " nine ten…");
}

private void test_excerpt_stays_on_the_mentions_line() {
    var text = "# Saturday walk\n\nWe started at Elizabeth Quay.\nThen the river.";
    var excerpt = HolderLinux.CardSuggestionsPresenter.excerpt(text, span_of(text, "Elizabeth Quay"));
    assert(excerpt != null);
    assert(excerpt.before == "We started at ");
    assert(excerpt.after == ".");
}

private void test_excerpt_drops_part_words() {
    var text = "abcdefghijklmnop MATCH qrstuvwxyzabcdefg";
    var excerpt = HolderLinux.CardSuggestionsPresenter.excerpt(text, span_of(text, "MATCH"), 4);
    assert(excerpt != null);
    assert(excerpt.before == "…");
    assert(excerpt.after == "…");
    var unbroken = "abcdefghMATCHijklmnop";
    excerpt = HolderLinux.CardSuggestionsPresenter.excerpt(unbroken, span_of(unbroken, "MATCH"), 4);
    assert(excerpt.before == "…efgh");
    assert(excerpt.after == "ijkl…");
}

private void test_excerpt_outside_the_text_is_none() {
    HolderLinux.PdfSearchRange past = {2, 40};
    HolderLinux.PdfSearchRange inside_a_letter = {4, 6};
    assert(HolderLinux.CardSuggestionsPresenter.excerpt("short", past) == null);
    assert(HolderLinux.CardSuggestionsPresenter.excerpt("Café", inside_a_letter) == null);
}

private void test_place_names_the_parents_or_the_top_level() {
    var path = new Gee.ArrayList<string>();
    assert(HolderLinux.CardSuggestionsPresenter.place(null) == null);
    assert(HolderLinux.CardSuggestionsPresenter.place(path) == null);
    path.add("Garden");
    assert(HolderLinux.CardSuggestionsPresenter.place(path) == "Top level");
    path.insert(0, " ");
    path.insert(0, "Notes");
    assert(HolderLinux.CardSuggestionsPresenter.place(path) == "Notes › Untitled");
}

private void test_opening_skips_the_title_heading_and_is_cut_between_words() {
    assert(HolderLinux.CardSuggestionsPresenter.opening("# Quartz Garden\n\nThe rose garden.", "quartz garden") == "The rose garden.");
    assert(HolderLinux.CardSuggestionsPresenter.opening("\n#compost #ferries", "Tagged") == "#compost #ferries");
    assert(HolderLinux.CardSuggestionsPresenter.opening("#\n####### seven", "Title") == "#");
    assert(HolderLinux.CardSuggestionsPresenter.opening("one two three", "Title", 10) == "one two…");
    assert(HolderLinux.CardSuggestionsPresenter.opening("onetwothree", "Title", 5) == "onetw…");
    assert(HolderLinux.CardSuggestionsPresenter.opening("## Quartz Garden\n\n", "Quartz Garden") == null);
}

private string P(string text) {
    return HolderLinux.CardSuggestionsPresenter.with_tag(text, "worms");
}

private void test_with_tag_follows_cores_tag_line() {
    assert(P("") == "#worms");
    assert(P("\n\n") == "#worms\n\n");
    assert(P("Body") == "Body\n\n#worms");
    assert(P("Body\n\n") == "Body\n\n#worms\n\n");
    assert(P("Body\r\n") == "Body\n\n#worms\r\n");
    assert(P("Body\n\n#heap #garden/roses") == "Body\n\n#heap #garden/roses #worms");
    // An existing tag line is kept as written, case and spacing and all.
    assert(P("Body\n\n#Heap\t#beds  \n") == "Body\n\n#Heap\t#beds #worms  \n");
    // Not a tag line: prose, a hex colour, or a lone #.
    assert(P("Body\n#heap and more") == "Body\n#heap and more\n\n#worms");
    assert(P("Body\n#fff") == "Body\n#fff\n\n#worms");
    assert(P("Body\n# Heading") == "Body\n# Heading\n\n#worms");
    // Already on the tag line, any case.
    assert(P("#worms") == "#worms");
    assert(P("Body\n\n#heap\t#Worms\n") == "Body\n\n#heap\t#Worms\n");
    // Elsewhere only core can say: in code it isn't a tag.
    assert(P("Run `a #worms b`") == "Run `a #worms b`\n\n#worms");
    // Not the tag: part of another, or not at a tag's start.
    assert(P("#wormsy") == "#wormsy #worms");
    assert(P("a#worms") == "a#worms\n\n#worms");
}

private void test_open_code_is_a_fence_never_closed() {
    foreach (var open in new string[] {
        "```\ncode", "Body\n\n   ~~~ sh\ncode\n```\n", "````\n```\n", "```\n``` more", "```\na\n```\n```\n#worms"
    }) {
        assert(HolderLinux.CardSuggestionsPresenter.ends_in_open_code(open));
    }
    foreach (var closed in new string[] {
        "", "Body", "```\ncode\n```", "```\ncode\n  `````  \n\nBody", "``` a `b` ```", "    ```\n    code", "> ```\n> code", "``\na"
    }) {
        assert(!HolderLinux.CardSuggestionsPresenter.ends_in_open_code(closed));
    }
    // Indented code isn't a tag line: the tag gets a line of its own.
    assert(P("Body\n\n    #heap") == "Body\n\n    #heap\n\n#worms");
    assert(P("Body\n\n\t#heap") == "Body\n\n\t#heap\n\n#worms");
}

private void test_text_links_name_a_card_by_title_or_id() {
    var targets = new Gee.ArrayList<string>();
    targets.add("quartz garden");
    targets.add("c9");
    assert(HolderLinux.CardSuggestionsPresenter.is_linked_in_text(targets,
        new HolderLinux.CardSummary("c1", "p1", "Quartz Garden", "", 0, null, 1, 1)));
    assert(HolderLinux.CardSuggestionsPresenter.is_linked_in_text(targets,
        new HolderLinux.CardSummary("c9", "p1", "Ferries", "", 0, null, 1, 1)));
    assert(!HolderLinux.CardSuggestionsPresenter.is_linked_in_text(targets,
        new HolderLinux.CardSummary("c2", "p1", "Quartz", "", 0, null, 1, 1)));
}

private void test_duplicates_are_cards_another_matches_exactly() {
    var keys = new Gee.HashMap<string, string>();
    keys["a"] = "Places\x1fRoses";
    keys["b"] = "Places\x1fRoses";
    keys["c"] = "Places\x1fRoses and more";
    keys["d"] = "Places\x1fRoses";
    var found = HolderLinux.CardSuggestionsPresenter.duplicates(keys);
    assert(found.size == 3 && found.contains("a") && found.contains("b") && found.contains("d"));
    keys.unset("b");
    keys.unset("d");
    assert(HolderLinux.CardSuggestionsPresenter.duplicates(keys).size == 0);
}

private void test_tags_to_show_leave_out_the_cards_own() {
    var suggested = new Gee.ArrayList<HolderLinux.SuggestedTag>();
    foreach (var tag in new string[] {"compost", "poetry", "garden/roses", "compost", "worms"}) {
        suggested.add(new HolderLinux.SuggestedTag(tag));
    }
    var shown = HolderLinux.CardSuggestionsPresenter.tags_to_show(suggested, {"poetry"}, 2);
    assert(shown.size == 2);
    assert(shown[0] == "compost");
    assert(shown[1] == "garden/roses");
}

private class LanguageFake : Object, HolderLinux.IPrimaryTranslationApi {
    public bool fail = false;

    public async HolderLinux.PrimaryTranslationSettings get_primary_translation_settings() throws Error {
        if (fail) {
            throw new IOError.FAILED("offline");
        }
        return new HolderLinux.PrimaryTranslationSettings("fr", {"en", "fr"});
    }

    public async HolderLinux.PrimaryTranslationSettings set_primary_translation_language(string language) throws Error {
        throw new IOError.NOT_SUPPORTED("unused"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: not called by these tests
    }

    public async HolderLinux.AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id) throws Error {
        throw new IOError.NOT_SUPPORTED("unused"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: not called by these tests
    }

    public async Gee.ArrayList<HolderLinux.SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language) throws Error {
        throw new IOError.NOT_SUPPORTED("unused"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: not called by these tests
    }
}

private string language_of(Object api) {
    var loop = new MainLoop();
    string language = "";
    HolderLinux.CardSuggestionsPresenter.primary_language.begin(api, (obj, res) => {
        language = HolderLinux.CardSuggestionsPresenter.primary_language.end(res);
        loop.quit();
    });
    loop.run();
    return language;
}

private void test_primary_language_falls_back_to_english() {
    var api = new LanguageFake();
    assert(language_of(api) == "fr");
    api.fail = true;
    assert(language_of(api) == "en");
    assert(language_of(new Object()) == "en");
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/card-suggestions/excerpt-utf8", test_excerpt_finds_the_match_by_utf8_bytes);
    Test.add_func("/holder/card-suggestions/excerpt-cut", test_excerpt_is_cut_between_words_on_one_line);
    Test.add_func("/holder/card-suggestions/excerpt-own-line", test_excerpt_stays_on_the_mentions_line);
    Test.add_func("/holder/card-suggestions/excerpt-part-words", test_excerpt_drops_part_words);
    Test.add_func("/holder/card-suggestions/excerpt-outside", test_excerpt_outside_the_text_is_none);
    Test.add_func("/holder/card-suggestions/place", test_place_names_the_parents_or_the_top_level);
    Test.add_func("/holder/card-suggestions/opening", test_opening_skips_the_title_heading_and_is_cut_between_words);
    Test.add_func("/holder/card-suggestions/with-tag", test_with_tag_follows_cores_tag_line);
    Test.add_func("/holder/card-suggestions/open-code", test_open_code_is_a_fence_never_closed);
    Test.add_func("/holder/card-suggestions/text-links", test_text_links_name_a_card_by_title_or_id);
    Test.add_func("/holder/card-suggestions/duplicates", test_duplicates_are_cards_another_matches_exactly);
    Test.add_func("/holder/card-suggestions/tags-to-show", test_tags_to_show_leave_out_the_cards_own);
    Test.add_func("/holder/card-suggestions/primary-language", test_primary_language_falls_back_to_english);
    return Test.run();
}

}
