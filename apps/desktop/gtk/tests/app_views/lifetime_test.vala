using GLib;

namespace HolderLinuxTests {

// Drops the caller's last reference to obj and reports whether it is then freed. A reference
// cycle keeps it alive: typically a closure that captures it, stored by something it owns.
private bool lt_freed_when_released(owned Object obj) {
    var weak = WeakRef(obj);
    obj = null;
    // GTK finishes some teardown, such as unrealizing, from the main loop. Each turn dispatches
    // what is ready once, so a source that is always ready cannot hold the test past the deadline.
    return lt_wait_until(() => {
        var alive = weak.get();
        return alive == null;
    });
}

// Runs the main loop until done returns true, for at most five seconds.
private bool lt_wait_until(owned ConditionFunc done) {
    var deadline = get_monotonic_time() + 5 * TimeSpan.SECOND;
    while (get_monotonic_time() < deadline) {
        if (done()) return true;
        MainContext.default().iteration(false);
        Thread.usleep(2000);
    }
    return done();
}

private void lt_check(string what, owned Object obj) {
    if (!lt_freed_when_released((owned) obj)) {
        Test.message("%s is still alive after its last reference was dropped", what);
        Test.fail();
    }
}

private void test_tool_views_are_freed() {
    lt_check("FlowboardToolView", new HolderLinux.FlowboardToolView());
    lt_check("ConnectionsToolView", new HolderLinux.ConnectionsToolView());
    lt_check("TagsToolView", new HolderLinux.TagsToolView());
    lt_check("ResourcesToolView", new HolderLinux.ResourcesToolView());
    lt_check("MilestonesToolView", new HolderLinux.MilestonesToolView());
    lt_check("HistoryToolView", new HolderLinux.HistoryToolView());
    lt_check("HistoryToolView (project)", new HolderLinux.HistoryToolView(HolderLinux.HistoryPart.PROJECT));
    lt_check("TrashToolView", new HolderLinux.TrashToolView());
    lt_check("AiPanel", new HolderLinux.AiPanel());
}

private void test_about_dialog_is_freed() {
    var dialog = new HolderLinux.AboutDialog(
        new HolderLinux.DebugLog(),
        new HolderLinux.LocalInfoFlowController(new AboutInfoContext(), new HolderLinux.LocalInfoController()),
        new SharingClipboard());
    lt_check("AboutDialog", (owned) dialog);
}

private void test_preferences_dialog_is_freed() {
    var view = new GtkSource.View();
    var buffer = (GtkSource.Buffer) view.get_buffer();
    var dialog = new HolderLinux.PreferencesDialog(buffer, view, null, null, new HolderLinux.EditorFontStyle(view));
    lt_check("PreferencesDialog", (owned) dialog);
}

private void test_project_settings_are_freed() {
    var api = new FakeGitHubApi();
    var project = SharingFixture.project("p1", "Notes", "plain", null);
    var sharing = new HolderLinux.SharingSettings(api, project);
    var settings = new Settings.with_backend(HolderLinux.AppSettings.SCHEMA_ID, SettingsBackend.memory_settings_backend_new());
    HolderLinux.ProjectOverrides.set_boolean(settings, project.project_id, HolderLinux.AppSettings.KEY_HIDE_LINE_NUMBERS, true);
    lt_check("ProjectSettingsDialog",
             new HolderLinux.ProjectSettingsDialog(api, project, (owned) sharing,
                 new HolderLinux.SyncSettings(api, project, SharingFixture.no_access()),
                 new HolderLinux.StorageSettings(api, project), settings));
    var encrypted = SharingFixture.project("p2", "Diary", "encrypted_git", null);
    lt_check("RecoveryFileDialog", new HolderLinux.RecoveryFileDialog(
        new HolderLinux.RecoveryController(new RecoveryFileContext()), project, "", new SharingFilePicker(),
        new SharingClipboard()));
    lt_check("InviteDialog", new HolderLinux.InviteDialog(new HolderLinux.ProjectInvite(api, encrypted),
                                                          new HolderLinux.GitHubAccountBox()));
}

private void test_keep_safe_dialog_is_freed() {
    var setup = new HolderLinux.GuidedSetup();
    var account = new HolderLinux.GitHubAccountBox();
    var access = new HolderLinux.ServerAccess(new HolderLinux.GitSyncController(), null);
    lt_check("KeepSafeDialog", new HolderLinux.KeepSafeDialog(
        setup, account, access, new HolderLinux.AppInfoUriLauncher(), new HolderLinux.GtkTextClipboard()));
    var on_a_server = new HolderLinux.KeepSafeDialog(
        setup, account, access, new HolderLinux.AppInfoUriLauncher(), new HolderLinux.GtkTextClipboard());
    on_a_server.show_place(false);
    lt_check("KeepSafeDialog on a server's page", (owned) on_a_server);
}

// Builders like the app's: closures in one method share a block holding the dialog and its entry,
// and the entry's handler keeps the block. Built in a function of their own, as the app's are, so
// the test does not hold that block itself.
private Adw.AlertDialog lt_scoped_dialog() {
    var dialog = new Adw.AlertDialog("Name", null);
    dialog.add_response("cancel", "Cancel");
    var entry = new Gtk.Entry();
    dialog.set_extra_child(entry);
    var handlers = HolderLinux.SignalScope.until_closed(dialog);
    handlers.add(entry, entry.changed.connect(() => {
        dialog.set_response_enabled("cancel", entry.get_text() != "");
    }));
    return dialog;
}

private Gtk.Box lt_scoped_form() {
    var form = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
    var button = new Gtk.Button.with_label("Save");
    form.append(button);
    var handlers = HolderLinux.SignalScope.until_removed(form);
    handlers.add(button, button.clicked.connect(() => {
        form.set_sensitive(false);
        button.set_label("Saved");
    }));
    return form;
}

private void test_a_scoped_dialog_is_freed_when_it_closes() {
    // libadwaita emits closed once the dialog has gone; emitting it here keeps the test off the
    // display and its close animation, which a slow machine can take seconds over.
    var dialog = lt_scoped_dialog();
    dialog.closed();
    lt_check("A closed dialog", (owned) dialog);
}

private void test_a_scoped_form_is_freed_when_it_is_removed() {
    var parent = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
    var form = lt_scoped_form();
    parent.append(form);
    parent.remove(form);
    lt_check("A removed form", (owned) form);
}

public void register_lifetime_tests() {
    av_add_test("/app-views/lifetime/scoped-dialog", test_a_scoped_dialog_is_freed_when_it_closes);
    av_add_test("/app-views/lifetime/scoped-form", test_a_scoped_form_is_freed_when_it_is_removed);
    av_add_test("/app-views/lifetime/tool-views", test_tool_views_are_freed);
    av_add_test("/app-views/lifetime/preferences-dialog", test_preferences_dialog_is_freed);
    av_add_test("/app-views/lifetime/about-dialog", test_about_dialog_is_freed);
    av_add_test("/app-views/lifetime/keep-safe-dialog", test_keep_safe_dialog_is_freed);
    av_add_test("/app-views/lifetime/project-settings", test_project_settings_are_freed);
}

}
