using GLib;

private void test_what_is_selected_is_the_name_or_the_address() {
    var word = new HolderLinux.WebLink.at("Gärten in Kew", 0, 7);
    assert(word.name == "Gärten" && word.address == "" && word.start == 0 && word.end == 6);
    assert(word.markdown("Gärten", "kew.org") == "[Gärten](https://kew.org)");

    foreach (var address in new string[] {
        "https://holder.team/a?b=c", "HTTP://example.org", "www.example.org", "mailto:a@example.org", "a@example.org"
    }) {
        var link = new HolderLinux.WebLink.at("ä " + address, 2, 2 + address.char_count());
        assert(link.address == address && link.name == "");
    }
    foreach (var name in new string[] { "https", "see https://holder.team", "a/b", "@someone" }) {
        assert(new HolderLinux.WebLink.at(name, 0, name.char_count()).name == name);
    }
    assert(new HolderLinux.WebLink.at("two\nlines", 0, 9).name == "two lines");
    var nothing = new HolderLinux.WebLink.at("text", 2, 2);
    assert(nothing.name == "" && nothing.address == "" && nothing.start == 2 && nothing.end == 2);
}

private void test_the_link_around_the_cursor_is_changed() {
    var text = "Ä [one](https://one.example) and [two [2\\]](https://two.example/a_(b) \"Title\").".replace("two [2", "two \\[2");
    var at = text.char_count(text.index_of("two \\["));
    var two = new HolderLinux.WebLink.at(text, at, at);
    assert(two.is_there_already && two.name == "two [2]" && two.address == "https://two.example/a_(b)");
    // Left as it is, it's the same text again.
    assert(text.substring(text.index_of_nth_char(two.start), text.index_of_nth_char(two.end) - text.index_of_nth_char(two.start)) ==
           two.markdown(two.name, two.address));
    assert(two.markdown("", "https://x.example") == "[https://x.example](https://x.example \"Title\")");

    // Beside it, or with more selected than the link, it is a new one.
    assert(!new HolderLinux.WebLink.at(text, 2, 2).is_there_already);
    assert(!new HolderLinux.WebLink.at(text, 0, 20).is_there_already);
    assert(new HolderLinux.WebLink.at(text, 2, 28).name == "one");
    // A picture isn't a link, and a place in Holder stays what it is.
    var picture = "ä ![a](https://a.org/b.png) and";
    foreach (var inside in new int[] { 4, 12, 25 }) {
        var after = new HolderLinux.WebLink.at(picture, inside, inside + 1);
        assert(!after.is_there_already && after.address == "" && after.name == "");
        assert(after.start == picture.char_count(picture.index_of(" and")) && after.end == after.start);
    }
    assert(new HolderLinux.WebLink.at("[a](files/b.pdf)", 2, 2).markdown("c", "files/b.pdf") == "[c](files/b.pdf)");
}

private void test_what_is_typed_becomes_a_link_that_works() {
    var link = new HolderLinux.WebLink.at("", 0, 0);
    assert(link.markdown("", " https://holder.team ") == "https://holder.team");
    assert(link.markdown("", "holder.team") == "https://holder.team");
    assert(link.markdown("", "a@example.org") == "<a@example.org>");
    assert(link.markdown("Mail", "a@example.org") == "[Mail](mailto:a@example.org)");
    assert(link.markdown("Here", "localhost:8080") == "[Here](https://localhost:8080)");
    assert(link.markdown("Call", "tel:123") == "[Call](tel:123)");
    assert(link.markdown("", "tel:123") == "[tel:123](tel:123)");
    assert(link.markdown("a [b]", "https://e.org/x (y)") == "[a \\[b\\]](https://e.org/x%20%28y%29)");
}

private void test_an_address_by_itself_is_kept_whole() {
    foreach (var address in new string[] {
        "https://example.org/a_page", "https://example.org/a_(b)", "www.example.org/x", "a.b@example.org"
    }) {
        foreach (var around in new string[] { "ä %s now", "(ä %s).", "%s", "one\n\nä %s,\n\ntwo" }) {
            var text = around.printf(address);
            var first = text.char_count(text.index_of(address));
            var last = first + address.char_count();
            foreach (var at in new int[] { first, first + 9, last }) {
                var link = new HolderLinux.WebLink.at(text, at, at);
                assert(link.address == address && link.name == "" && !link.is_there_already);
                assert(link.start == first && link.end == last);
            }
            // Part of it selected is no name for a link inside it.
            assert(new HolderLinux.WebLink.at(text, first + 9, first + 12).address == address);
        }
    }
    var mail = new HolderLinux.WebLink.at("to <a@example.org> now", 6, 6);
    assert(mail.address == "a@example.org" && mail.start == 3 && mail.end == 18);
    assert(mail.markdown("Ann", mail.address) == "[Ann](mailto:a@example.org)");
    assert(new HolderLinux.WebLink.at("see https://a.org. Then", 18, 18).address == "");
    foreach (var mark in new string[] { "**", "_", "~~", "`" }) {
        var marked = new HolderLinux.WebLink.at(mark + "https://a.org/x_y" + mark, 8, 8);
        assert(marked.address == "https://a.org/x_y" && marked.start == mark.length);
    }
}

private void test_a_name_stays_as_it_was_written() {
    foreach (var text in new string[] { "[2 \\* 3](https://a.org)", "[a \\\\ b](https://a.org)", "[C:\\dir](https://a.org)" }) {
        var link = new HolderLinux.WebLink.at(text, 3, 3);
        assert(link.is_there_already && link.markdown(link.name, link.address) == text);
        assert(link.markdown(link.name, "https://b.org") == text.replace("a.org", "b.org"));
    }
    assert(new HolderLinux.WebLink.at("", 0, 0).markdown("my dir\\\\", "https://a.org") == "[my dir\\\\](https://a.org)");
    assert(new HolderLinux.WebLink.at("", 0, 0).markdown("dir\\", "https://a.org") == "[dir\\\\](https://a.org)");
}

private void test_a_card_full_of_links_is_quick() {
    var text = new StringBuilder();
    for (int i = 0; i < 6000; i++) text.append("- [Paper %d, ä](https://example.org/%d)\n%s".printf(i, i, i % 20 == 0 ? "\n" : ""));
    var at = text.str.char_count(text.str.index_of("Paper 5990"));
    var timer = new Timer();
    assert(new HolderLinux.WebLink.at(text.str, at, at).address == "https://example.org/5990");
    Test.message("%.1f ms", timer.elapsed() * 1000);
    assert(timer.elapsed() < 1);
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/web-link/selected", test_what_is_selected_is_the_name_or_the_address);
    Test.add_func("/holder/web-link/around-the-cursor", test_the_link_around_the_cursor_is_changed);
    Test.add_func("/holder/web-link/typed", test_what_is_typed_becomes_a_link_that_works);
    Test.add_func("/holder/web-link/plain-address", test_an_address_by_itself_is_kept_whole);
    Test.add_func("/holder/web-link/name-as-written", test_a_name_stays_as_it_was_written);
    Test.add_func("/holder/web-link/many", test_a_card_full_of_links_is_quick);
    return Test.run();
}
