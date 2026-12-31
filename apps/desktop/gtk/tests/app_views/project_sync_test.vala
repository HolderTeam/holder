using GLib;

namespace HolderLinuxTests {

// Project Settings → Sync.

private SharingFixture ps_open(HolderLinux.Project project) {
    var f = new SharingFixture();
    f.api.shelf = new Gee.ArrayList<HolderLinux.Project>();
    f.api.shelf.add(project);
    f.open(project);
    f.dialog.show_category("sync");
    assert(wait_for_condition(() => f.sync.page.get_mapped()));
    return f;
}

private HolderLinux.Project ps_synced(HolderLinux.ProjectSyncState? state = null, string privacy = "encrypted_git") {
    return new HolderLinux.Project("p1", "My notes", privacy, "/tmp/p1", 1, 1, "git@github.com:alice/notes.git",
                                   state ?? new HolderLinux.ProjectSyncState(null, 900, 900));
}

private void test_sync_texts() {
    assert(HolderLinux.SyncText.server("git@github.com:alice/notes.git") == "GitHub");
    assert(HolderLinux.SyncText.server("https://gitlab.com/alice/notes.git") == "GitLab");
    assert(HolderLinux.SyncText.server("git@git.example.com:alice/notes.git") == "git.example.com");
    assert(HolderLinux.SyncText.server("/srv/notes.git") == "Git Server");
    assert(HolderLinux.SyncText.repository("git@github.com:alice/notes.git") == "alice/notes");
    assert(HolderLinux.SyncText.repository("/srv/notes.git") == "/srv/notes.git");

    var synced = ps_synced();
    assert(HolderLinux.SyncText.state(synced, 930) == "Synced just now");
    assert(HolderLinux.SyncText.state(synced, 960) == "Synced 1 minute ago");
    assert(HolderLinux.SyncText.state(synced, 900 + 7200) == "Synced 2 hours ago");
    assert(HolderLinux.SyncText.state(synced, 900 + 86400 * 3) == "Synced 3 days ago");
    assert(HolderLinux.SyncText.state(ps_synced(new HolderLinux.ProjectSyncState()), 930) == "Not synced yet");
}

private void test_the_sync_page_shows_the_server() {
    var f = ps_open(ps_synced());
    f.expect("alice/notes · Synced");
    f.expect("locked before they leave this device");

    av_button_with_label(f.sync.page, "Open").clicked();
    assert(f.launcher.uri == "https://github.com/alice/notes");
    av_button_with_label(f.sync.page, "Copy").clicked();
    assert(f.clipboard.text == "git@github.com:alice/notes.git");

    var pulls = 0;
    f.sync.pulled.connect(() => { pulls++; });
    av_button_with_label(f.sync.page, "Sync Now").clicked();
    assert(wait_for_condition(() => f.api.sync_project_git_calls == 1 && pulls == 1));
    assert(wait_for_condition(() => av_button_with_label(f.sync.page, "Sync Now").get_sensitive()));
}

private void test_a_project_only_here_offers_to_keep_it_safe() {
    var f = ps_open(SharingFixture.project("p2", "Local", "plain", null));
    assert(f.sync.summary() == "Only on this device");
    f.expect("If you lose this computer, you lose these cards.");
    var asked = false;
    f.sync.keep_safe_requested.connect(() => { asked = true; });
    av_button_with_label(f.sync.page, "Keep It Safe…").clicked();
    assert(asked);
}

private void test_stopping_syncing_asks_first() {
    var f = ps_open(ps_synced());
    f.sync.confirm_stopping();
    ((!) f.sync.confirming).response("keep");
    av_settle();
    assert(f.api.set_project_git_remote_calls == 0);

    f.sync.confirm_stopping();
    assert(((!) f.sync.confirming).body.contains("the copy on GitHub stays there"));
    f.api.shelf.clear();
    f.api.shelf.add(SharingFixture.project("p1", "My notes", "encrypted_git", null));
    ((!) f.sync.confirming).response("stop");
    f.expect("Only on This Device");
    assert(f.api.set_project_git_remote_calls == 1 && f.api.last_git_remote_url == null);
    assert(f.sync.summary() == "Only on this device");
}

private void test_a_failed_sync_says_why() {
    var f = ps_open(ps_synced(new HolderLinux.ProjectSyncState(null, 900, 900, 0, 0, "", "", "The disk is full.")));
    f.expect("alice/notes · Couldn't sync");
    f.expect("The disk is full.");
}

private void test_two_versions_of_a_card_can_be_compared() {
    var project = ps_synced();
    project.sync.conflict_copies.add(new HolderLinux.GitConflictCopy("c2", "Plan (other)", "c1", "Plan", false));
    project.sync.conflict_copies.add(new HolderLinux.GitConflictCopy("c4", "List (other)", "c3", "List", true));
    var f = ps_open(project);
    f.expect("The original is in Trash");
    var compared = "";
    f.sync.compare_requested.connect((original_id, copy_id) => { compared = original_id + " " + copy_id; });
    av_button_with_label(f.sync.page, "Compare…").clicked();
    assert(compared == "c1 c2");
}

// Redrawing takes away the button somebody is about to press.
private void test_a_refresh_leaves_what_is_the_same() {
    var f = ps_open(ps_synced());
    av_settle();
    var button = av_button_with_label(f.sync.page, "Sync Now");
    var changes = 0;
    f.sync.changed.connect(() => { changes++; });
    f.sync.refresh.begin();
    av_settle();
    assert(av_button_with_label(f.sync.page, "Sync Now") == button && changes == 0);
}

private void test_changing_the_server() {
    var project = ps_synced();
    var f = ps_open(project);
    var server = new PretendGitServer();
    f.api.server = server;
    f.sync.change_server();
    var dialog = (!) f.sync.changing;

    dialog.address_entry.text = "https://example.com/alice/notes.git";
    dialog.connect_project.begin();
    assert(dialog.note.label.contains("web address"));

    dialog.address_entry.text = "git@github.com:alice/notes.git";
    dialog.connect_project.begin();
    assert(wait_for_condition(() => dialog.note.label == "That's the address it has now."));

    dialog.address_entry.text = "git@example.com:alice/new.git";
    dialog.connect_project.begin();
    assert(wait_for_condition(() => dialog.note.label.contains("no repository at that address")));
    assert(project.git_remote_url == "git@github.com:alice/notes.git");

    server.empty.add("git@example.com:alice/new.git");
    dialog.connect_project.begin();
    assert(wait_for_condition(() => project.git_remote_url == "git@example.com:alice/new.git"));
    f.expect("alice/new");
    assert(f.sync.summary() == "example.com");
}

internal void register_project_sync_tests() {
    av_add_test("/app_views/project_sync/texts", test_sync_texts);
    av_add_test("/app_views/project_sync/server", test_the_sync_page_shows_the_server);
    av_add_test("/app_views/project_sync/only_here", test_a_project_only_here_offers_to_keep_it_safe);
    av_add_test("/app_views/project_sync/stop", test_stopping_syncing_asks_first);
    av_add_test("/app_views/project_sync/failed", test_a_failed_sync_says_why);
    av_add_test("/app_views/project_sync/versions", test_two_versions_of_a_card_can_be_compared);
    av_add_test("/app_views/project_sync/refresh", test_a_refresh_leaves_what_is_the_same);
    av_add_test("/app_views/project_sync/change", test_changing_the_server);
}

}
