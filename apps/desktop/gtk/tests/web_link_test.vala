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
    assert(!new HolderLinux.WebLink.at("![a](b.png)", 3, 3).is_there_already);
    assert(new HolderLinux.WebLink.at("[a](files/b.pdf)", 2, 2).markdown("c", "files/b.pdf") == "[c](files/b.pdf)");
}

private void test_what_is_typed_becomes_a_link_that_works() {
    var link = new HolderLinux.WebLink.at("", 0, 0);
    assert(link.markdown("", " https://holder.team ") == "https://holder.team");
    assert(link.markdown("", "holder.team") == "https://holder.team");
    assert(link.markdown("Mail", "a@example.org") == "[Mail](mailto:a@example.org)");
    assert(link.markdown("Here", "localhost:8080") == "[Here](https://localhost:8080)");
    assert(link.markdown("Call", "tel:123") == "[Call](tel:123)");
    assert(link.markdown("", "tel:123") == "[tel:123](tel:123)");
    assert(link.markdown("a [b]", "https://e.org/x (y)") == "[a \\[b\\]](https://e.org/x%20%28y%29)");
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/web-link/selected", test_what_is_selected_is_the_name_or_the_address);
    Test.add_func("/holder/web-link/around-the-cursor", test_the_link_around_the_cursor_is_changed);
    Test.add_func("/holder/web-link/typed", test_what_is_typed_becomes_a_link_that_works);
    return Test.run();
}
