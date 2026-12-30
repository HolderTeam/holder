using GLib;

namespace HolderLinuxTests {

// GitHub's own published host key and its fingerprint, as a known answer.
private const string KS_KEY = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";
private const string KS_FINGERPRINT = "SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU";
private const string KS_ADDRESS = "ssh://git@git.example.com:2222/alice/notes.git";

private bool ks_says(GitSyncViewHarness h, string text) {
    return ks_label_with(h.view.keep_safe.widget, text);
}

private bool ks_label_with(Gtk.Widget root, string text) {
    if (root is Gtk.Label && ((Gtk.Label) root).get_visible() && ((Gtk.Label) root).get_text().contains(text)) return true;
    for (var child = root.get_first_child(); child != null; child = ((!) child).get_next_sibling()) {
        if (ks_label_with((!) child, text)) return true;
    }
    return false;
}

private void ks_expect(GitSyncViewHarness h, string text) {
    if (!wait_for_condition(() => ks_says(h, text), 5000)) {
        Test.message("not shown: %s", text);
        assert_not_reached();
    }
}

private GitSyncViewHarness ks_harness() {
    return new GitSyncViewHarness(null, true, true, true, false, null, true);
}

private string ks_known_hosts(GitSyncViewHarness h) {
    string text;
    try {
        FileUtils.get_contents(Path.build_filename(h.home, ".ssh", "known_hosts"), out text);
    } catch (FileError e) {
        return "";
    }
    return text;
}

private void ks_try(GitSyncViewHarness h, string address) {
    h.view.keep_safe.address_entry.set_text(address);
    assert(h.view.keep_safe.server_btn.get_sensitive());
    h.view.keep_safe.server_btn.clicked();
}

private void ks_test_a_server_is_set_up_from_its_address() {
    var h = ks_harness();
    var pulls = 0;
    h.view.project_pulled.connect((_) => { pulls++; });
    assert(!h.view.keep_safe.server_btn.get_sensitive());
    ks_try(h, "  git@git.example.com:alice/notes.git ");
    if (!h.wait_for_toast("Project 1 is on its server now.")) {
        Test.message("toasts: %s errors: %s", string.joinv("|", h.toasts.to_array()), string.joinv("|", h.errors.to_array()));
        assert_not_reached();
    }
    assert(h.api.last_git_remote_url == "git@git.example.com:alice/notes.git");
    assert(h.errors.size == 0);
    // An empty repository has nothing to bring in, but the list's project has a server now.
    assert(pulls == 0);
    assert(wait_for_condition(() => !((HolderLinux.Project) h.store.get_item(0)).is_only_here, 5000));
    var safe = h.named_label("git-what-is-safe").get_text();
    assert(safe.contains("the server can't read them") && safe.contains("save a recovery file"));
    var asked = 0;
    h.view.save_recovery_file_requested.connect(() => { asked++; });
    gsv_button(h.view.widget, "Save a recovery file…").clicked();
    assert(asked == 1);
}

private void ks_test_a_web_address_is_explained() {
    var h = ks_harness();
    ks_try(h, "https://git.example.com/alice/notes.git");
    ks_expect(h, "That's a web address");
    assert(h.api.test_project_git_remote_calls == 0);
}

private void ks_test_why_a_server_refused_is_said_plainly() {
    string[,] cases = {
        { "auth_failed", "didn't let Holder in" },
        { "not_found", "no repository at that address" },
        { "network_error", "Couldn't reach the server" },
        { "invalid_remote_url", "doesn't look like a repository's address" },
        { "unknown_error", "Couldn't set it up. it broke" }
    };
    for (var i = 0; i < cases.length[0]; i++) {
        var h = ks_harness();
        h.api.test_project_git_remote_status = cases[i, 0];
        h.api.test_project_git_remote_error = "it broke";
        ks_try(h, KS_ADDRESS);
        ks_expect(h, cases[i, 1]);
        assert(((HolderLinux.Project) h.store.get_item(0)).is_only_here);
        assert(h.toasts.size == 0);
        assert(!h.view.keep_safe.trust_btn.get_visible());
    }
}

private void ks_test_the_key_is_shown_or_made() {
    var h = ks_harness();
    h.view.keep_safe.refresh.begin();
    h.settle();
    assert(ks_says(h, "It doesn't have one yet"));
    assert(!h.view.keep_safe.copy_key_btn.get_visible());
    h.fake().keygen_writes_key = true;
    h.view.keep_safe.make_key_btn.clicked();
    ks_expect(h, "ssh-ed25519 AAAAFAKEKEY");
    assert(!h.view.keep_safe.make_key_btn.get_visible());
    h.view.keep_safe.copy_key_btn.clicked();
    assert(h.clipboard.texts.size == 1 && h.clipboard.texts[0].has_prefix("ssh-ed25519 AAAAFAKEKEY"));

    // A private key without its public half is someone's: it's never written over.
    var other = ks_harness();
    var folder = Path.build_filename(other.home, ".ssh");
    var private_key = Path.build_filename(folder, "id_ed25519");
    DirUtils.create_with_parents(folder, 0700);
    try { FileUtils.set_contents(private_key, "mine"); } catch (Error e) { assert_not_reached(); }
    other.fake().keygen_writes_key = true;
    other.view.keep_safe.make_key_btn.clicked();
    ks_expect(other, "Couldn't make a key");
    string kept;
    try { FileUtils.get_contents(private_key, out kept); } catch (Error e) { assert_not_reached(); }
    assert(kept == "mine");
}

private void ks_test_a_new_server_is_trusted_only_when_asked() {
    var h = ks_harness();
    h.api.test_project_git_remote_status = "unknown_server";
    h.api.test_project_git_remote_error = "nobody has said to trust its key yet";
    h.fake().scan = "# git.example.com:2222 SSH-2.0\n[git.example.com]:2222 ssh-rsa AAAAB3Nz\n[git.example.com]:2222 " + KS_KEY;
    ks_try(h, KS_ADDRESS);
    ks_expect(h, KS_FINGERPRINT);
    assert(h.view.keep_safe.trust_btn.get_visible());
    assert(ks_known_hosts(h) == "");
    // Another address isn't the server that was asked about.
    h.view.keep_safe.address_entry.set_text("git@elsewhere.example:notes.git");
    assert(!h.view.keep_safe.trust_btn.get_visible());

    ks_try(h, KS_ADDRESS);
    ks_expect(h, KS_FINGERPRINT);
    // What's already in the file stays, even without a last newline.
    var folder = Path.build_filename(h.home, ".ssh");
    DirUtils.create_with_parents(folder, 0700);
    try { FileUtils.set_contents(Path.build_filename(folder, "known_hosts"), "old.example ssh-rsa AAAA"); }
    catch (Error e) { assert_not_reached(); }
    h.api.test_project_git_remote_status = "reachable";
    h.api.test_project_git_remote_error = "";
    h.view.keep_safe.trust_btn.clicked();
    assert(h.wait_for_toast("Project 1 is on its server now."));
    assert(ks_known_hosts(h) == "old.example ssh-rsa AAAA\n[git.example.com]:2222 " + KS_KEY + "\n");
}

private void ks_test_a_changed_server_is_never_offered() {
    var h = ks_harness();
    h.api.test_project_git_remote_status = "unknown_server";
    h.api.test_project_git_remote_error = "nobody has said to trust its key yet";
    h.fake().known = true;
    h.fake().scan = "[git.example.com]:2222 " + KS_KEY;
    ks_try(h, KS_ADDRESS);
    ks_expect(h, "has a different key from the one this device knows it by");
    assert(!h.view.keep_safe.trust_btn.get_visible());

    h.api.test_project_git_remote_trusted_elsewhere = true;
    ks_try(h, KS_ADDRESS);
    ks_expect(h, "already trusted its new key on another of your devices");
    assert(!h.view.keep_safe.trust_btn.get_visible());

    var silent = ks_harness();
    silent.api.test_project_git_remote_status = "unknown_server";
    silent.api.test_project_git_remote_error = "nobody has said to trust its key yet";
    ks_try(silent, KS_ADDRESS);
    ks_expect(silent, "couldn't read the server's key");
    assert(!silent.view.keep_safe.trust_btn.get_visible());
}

private void ks_test_addresses_name_their_server() {
    string[,] cases = {
        { "git@example.com:alice/notes.git", "example.com", "22" },
        { "example.com:notes.git", "example.com", "22" },
        { "ssh://git@example.com/alice/notes.git", "example.com", "22" },
        { "ssh://git@example.com:2222/alice/notes.git", "example.com", "2222" },
        { "ssh://git@[::1]:2222/notes.git", "::1", "2222" }
    };
    string host, port;
    for (var i = 0; i < cases.length[0]; i++) {
        assert(HolderLinux.ServerIdentity.parse_address(cases[i, 0], out host, out port));
        assert(host == cases[i, 1] && port == cases[i, 2]);
    }
    foreach (var bad in new string[] { "", "notes", "/srv/notes.git", "https://example.com/notes.git",
                                       "git@-oProxyCommand=x:notes.git", "git@-v:notes.git", "ssh://-v/notes.git" }) {
        assert(!HolderLinux.ServerIdentity.parse_address(bad, out host, out port));
    }
}

private void ks_test_the_other_ways_are_folded_away() {
    var h = ks_harness();
    var manual = h.remote_entry();
    assert(!manual.is_ancestor(h.view.widget) || !ks_shown(manual, h.view.widget));
    ((Gtk.ToggleButton) gsv_button(h.view.widget, "More ways to set this up")).set_active(true);
    assert(ks_shown(manual, h.view.widget));
}

private bool ks_shown(Gtk.Widget widget, Gtk.Widget top) {
    for (Gtk.Widget? at = widget; at != null && at != top; at = ((!) at).get_parent()) {
        if (!((!) at).get_visible()) return false;
    }
    return true;
}

public void register_git_sync_view_keep_safe_tests() {
    var prefix = "/holder/git-sync-view/keep-safe/";
    Test.add_func(prefix + "server", ks_test_a_server_is_set_up_from_its_address);
    Test.add_func(prefix + "web-address", ks_test_a_web_address_is_explained);
    Test.add_func(prefix + "refused", ks_test_why_a_server_refused_is_said_plainly);
    Test.add_func(prefix + "key", ks_test_the_key_is_shown_or_made);
    Test.add_func(prefix + "new-server", ks_test_a_new_server_is_trusted_only_when_asked);
    Test.add_func(prefix + "changed-server", ks_test_a_changed_server_is_never_offered);
    Test.add_func(prefix + "addresses", ks_test_addresses_name_their_server);
    Test.add_func(prefix + "other-ways", ks_test_the_other_ways_are_folded_away);
}

}
