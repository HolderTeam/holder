using GLib;

namespace HolderLinux.Tests {

private void test_extract_internal_links_deduplicates_and_skips_empty_targets() {
    var controller = new HolderLinux.InternalLinkController();

    var result = controller.extract_internal_links("[[Alpha]] [[ Alpha ]] [[Beta]] [[]] [[Gamma]]");

    assert(result.size == 3);
    assert(result[0] == "Alpha");
    assert(result[1] == "Beta");
    assert(result[2] == "Gamma");
}

private void test_extract_internal_links_returns_empty_for_blank_or_no_match_text() {
    var controller = new HolderLinux.InternalLinkController();

    var blank = controller.extract_internal_links("");
    assert(blank.size == 0);

    var no_match = controller.extract_internal_links("plain text without wiki links");
    assert(no_match.size == 0);
}

private void test_extract_target_from_line_requires_cursor_inside_complete_link() {
    var controller = new HolderLinux.InternalLinkController();
    var line = "Before [[Alpha Link]] after";

    assert(controller.extract_target_from_line("", 0) == null);
    assert(controller.extract_target_from_line(line, -1) == null);
    assert(controller.extract_target_from_line(line, 0) == null);
    assert(controller.extract_target_from_line(line, 10) == "Alpha Link");
    assert(controller.extract_target_from_line(line, 100) == null);
    assert(controller.extract_target_from_line("Before [[Unclosed", 12) == null);
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/internal-link/extract-internal-links", test_extract_internal_links_deduplicates_and_skips_empty_targets);
    Test.add_func("/holder/internal-link/extract-internal-links-empty-or-no-match",
                  test_extract_internal_links_returns_empty_for_blank_or_no_match_text);
    Test.add_func("/holder/internal-link/extract-target-from-line", test_extract_target_from_line_requires_cursor_inside_complete_link);
    return Test.run();
}

}
