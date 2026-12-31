using GLib;

namespace HolderLinuxTests {

internal class FakeMissingProjectsApi : MainControllerFakeApi, HolderLinux.IMissingProjectsApi {
    public Gee.ArrayList<HolderLinux.MissingProject> missing = new Gee.ArrayList<HolderLinux.MissingProject>();
    public Gee.ArrayList<string> opened = new Gee.ArrayList<string>();
    // What opening a project leaves to do: its cards still have to be fetched.
    public bool comes_without_cards = false;
    public string? failure = null;
    public int list_missing_calls = 0;

    public async Gee.ArrayList<HolderLinux.MissingProject> list_missing_projects(bool removed = false) throws Error {
        if (!removed) list_missing_calls++;
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        var copy = new Gee.ArrayList<HolderLinux.MissingProject>();
        copy.add_all(removed ? off_the_list : missing);
        return copy;
    }

    public Gee.ArrayList<HolderLinux.MissingProject> off_the_list = new Gee.ArrayList<HolderLinux.MissingProject>();
    public string? remove_failure = null;

    public async void remove_missing_project(string project_id) throws Error {
        if (remove_failure != null) throw new HolderLinux.ApiError.CONFLICT((!) remove_failure);
        var found = (!) missing.first_match((project) => project.project_id == project_id);
        missing.remove(found);
        off_the_list.add(found);
    }

    public async void open_missing_project(string project_id) throws Error {
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        opened.add(project_id);
        var found = missing.first_match((project) => project.project_id == project_id)
            ?? off_the_list.first_match((project) => project.project_id == project_id);
        missing.remove((!) found);
        off_the_list.remove((!) found);
        if (comes_without_cards) {
            missing.add(new HolderLinux.MissingProject(project_id, found.name, "not_fetched"));
        }
    }

    public string? home = null;
    public bool own_home_was_used = false;
    public Gee.ArrayList<string> removed = new Gee.ArrayList<string>();

    public async void use_project_as_home(string project_id) throws Error {
        if (own_home_was_used) throw new HolderLinux.ApiError.CONFLICT("conflict: notes.txt is in the way");
        home = project_id;
    }

    public async void remove_project_from_device(string project_id) throws Error {
        removed.add(project_id);
    }

    public override async HolderLinux.GitSyncResult sync_project_git(string project_id,
                                                                    string branch = "") throws Error {
        var result = yield base.sync_project_git(project_id, branch);
        var found = missing.first_match((project) => project.project_id == project_id);
        if (found != null) missing.remove((!) found);
        return result;
    }
}

private class MissingProjectsFixture : Object {
    public FakeMissingProjectsApi api = new FakeMissingProjectsApi();
    public HolderLinux.MissingProjectsDialog dialog;
    public Gee.ArrayList<string> arrived = new Gee.ArrayList<string>();
    public Gee.ArrayList<string> shown = new Gee.ArrayList<string>();
    private Adw.Window window = new Adw.Window();

    public void open() {
        dialog = new HolderLinux.MissingProjectsDialog(api, api, 1);
        dialog.project_arrived.connect((project_id, show) => {
            arrived.add(project_id);
            if (show) shown.add(project_id);
        });
        window.set_default_size(900, 700);
        window.present();
        dialog.present(window);
        dialog.refresh.begin();
        av_settle();
    }

    public bool shows(string text) {
        return av_find_label(dialog, text) != null;
    }

    public Adw.AlertDialog question() {
        assert(wait_for_condition(() => window.get_visible_dialog() is Adw.AlertDialog));
        var dialog = (Adw.AlertDialog) (!) window.get_visible_dialog();
        wait_for_dialog_open_frames(dialog);
        return dialog;
    }

    public bool question_gone() {
        return wait_for_condition(() => !(window.get_visible_dialog() is Adw.AlertDialog));
    }

    public void close() {
        dialog.force_close();
        window.destroy();
        av_settle();
    }
}

private void test_a_project_taken_off_this_device_can_be_brought_back() {
    var f = new MissingProjectsFixture();
    f.api.missing.add(new HolderLinux.MissingProject("p7", "Garden <3", "removed_here", true));
    f.open();
    assert(f.shows("Garden <3"));
    assert(f.shows("It was taken off this device."));

    av_button_with_label(f.dialog, "Bring Back").clicked();
    assert(wait_for_condition(() => f.arrived.size == 1));
    assert(f.api.opened[0] == "p7");
    // It came back whole, so there was nothing to fetch.
    assert(f.api.sync_project_git_calls == 0);
    assert(wait_for_condition(() => f.shows(HolderLinux.MissingProjectsText.NONE)));
    f.close();
}

private void test_a_finished_project_can_be_removed_and_brought_back() {
    var f = new MissingProjectsFixture();
    f.api.missing.add(new HolderLinux.MissingProject("p7", "Garden", "removed_here", true));
    int changes = 0;
    f.open();
    f.dialog.list_changed.connect(() => { changes++; });
    assert(!f.shows("Removed Projects"));

    // It asks first, and says when it can't.
    f.api.remove_failure = "Home is locked";
    av_button_with_tooltip(f.dialog, "Remove from your projects…").clicked();
    av_answer(f.question(), "cancel");
    assert(f.question_gone());
    assert(f.api.off_the_list.is_empty && !f.shows("Couldn't remove it from your projects: Home is locked"));
    av_button_with_tooltip(f.dialog, "Remove from your projects…").clicked();
    av_answer(f.question(), "remove");
    assert(wait_for_condition(() => f.shows("Couldn't remove it from your projects: Home is locked")));
    assert(f.question_gone() && changes == 0);

    f.api.remove_failure = null;
    av_button_with_tooltip(f.dialog, "Remove from your projects…").clicked();
    av_answer(f.question(), "remove");
    assert(wait_for_condition(() => changes == 1 && f.shows("Removed Projects")));
    assert(f.shows(HolderLinux.MissingProjectsText.NONE));
    assert(f.shows("You removed it from your list."));

    assert(f.question_gone());
    av_button_with_label(f.dialog, "Bring Back").clicked();
    assert(wait_for_condition(() => f.arrived.size == 1));
    assert(f.api.opened[0] == "p7");
    assert(wait_for_condition(() => !f.shows("Removed Projects")));
    f.close();
}

private void test_a_project_without_its_cards_is_synced() {
    var f = new MissingProjectsFixture();
    f.api.missing.add(new HolderLinux.MissingProject("p7", "Garden", "removed_here", true));
    f.api.missing.add(new HolderLinux.MissingProject("p8", "Recipes", "not_fetched", false, "no route to host"));
    f.api.comes_without_cards = true;
    f.open();
    assert(f.shows("Its cards couldn't be fetched: no route to host"));

    av_button_with_label(f.dialog, "Sync Now").clicked();
    assert(wait_for_condition(() => f.arrived.size == 1));
    assert(f.api.opened.is_empty);
    assert(f.api.last_git_project_id == "p8");
    assert(f.shown.size == 1);

    assert(wait_for_condition(() => !f.shows("Recipes")));
    av_button_with_label(f.dialog, "Bring Back").clicked();
    assert(wait_for_condition(() => f.arrived.size == 2));
    assert(f.api.last_git_project_id == "p7");
    f.close();
}

private void test_a_project_whose_cards_cannot_be_fetched_is_not_opened() {
    var f = new MissingProjectsFixture();
    f.api.missing.add(new HolderLinux.MissingProject("p8", "Recipes", "not_fetched", false, "no route to host"));
    f.api.fail_sync_project_git = true;
    f.open();
    av_button_with_label(f.dialog, "Sync Now").clicked();
    assert(wait_for_condition(() => f.arrived.size == 1));
    assert(f.shown.is_empty);
    f.close();
}

private void test_what_went_wrong_is_said() {
    var f = new MissingProjectsFixture();
    f.api.missing.add(new HolderLinux.MissingProject("p7", "Garden", "removed_here", true));
    f.open();
    f.api.failure = "the keyring is locked";
    av_button_with_label(f.dialog, "Bring Back").clicked();
    assert(wait_for_condition(() => f.shows("Couldn't look for your projects: the keyring is locked")));
    assert(f.arrived.is_empty);
    // It can be tried again.
    f.api.failure = null;
    av_button_with_label(f.dialog, "Bring Back").clicked();
    assert(wait_for_condition(() => f.arrived.size == 1));

    // A project whose cards still can't be fetched stays listed.
    f.api.missing.add(new HolderLinux.MissingProject("p8", "Recipes", "not_fetched"));
    f.api.fail_sync_project_git = true;
    f.dialog.refresh.begin();
    av_settle();
    av_button_with_label(f.dialog, "Sync Now").clicked();
    assert(wait_for_condition(() => f.shows("Its cards couldn't be fetched: sync project git failed")));
    assert(f.shows("Recipes"));
    f.close();
}

private void test_each_reason_says_what_to_do() {
    var removed = new HolderLinux.MissingProject("p", "Garden", "removed_here");
    var damaged = new HolderLinux.MissingProject("p", "", "cannot_open", false, "its record can't be read");
    var elsewhere = new HolderLinux.MissingProject("p", "Garden", "never_synced");
    var unopened = new HolderLinux.MissingProject("p", "Garden", "cannot_open", true);
    var waiting = new HolderLinux.MissingProject("p", "Garden", "not_fetched");
    var failed = new HolderLinux.MissingProject("p", "Garden", "not_fetched", false, "no");
    assert(HolderLinux.MissingProjectsText.why(removed).contains("nothing to bring back"));
    assert(HolderLinux.MissingProjectsText.why(damaged).contains("newer version"));
    assert(HolderLinux.MissingProjectsText.name(damaged) == "A project whose name can't be read");
    assert(HolderLinux.MissingProjectsText.why(elsewhere).contains("choose Sync and keep it safe"));
    foreach (var project in new HolderLinux.MissingProject[] { removed, damaged, elsewhere }) {
        assert(HolderLinux.MissingProjectsText.action(project) == "");
    }
    assert(HolderLinux.MissingProjectsText.action(unopened) == "Try Again");
    assert(HolderLinux.MissingProjectsText.action(waiting) == "Sync Now");

    assert(HolderLinux.MissingProjectsText.can_be_removed(removed));
    assert(HolderLinux.MissingProjectsText.can_be_removed(elsewhere));
    assert(!HolderLinux.MissingProjectsText.can_be_removed(damaged));
    assert(!HolderLinux.MissingProjectsText.can_be_removed(waiting));
    assert(HolderLinux.MissingProjectsText.action_for_removed(unopened) == "Bring Back");
    assert(HolderLinux.MissingProjectsText.action_for_removed(elsewhere) == "");
    assert(HolderLinux.MissingProjectsText.why_removed(elsewhere) == HolderLinux.MissingProjectsText.why(elsewhere));

    // The project list stays quiet about what the person did, or what is still on its way.
    var missing = new Gee.ArrayList<HolderLinux.MissingProject>();
    missing.add(removed);
    missing.add(waiting);
    assert(HolderLinux.MissingProjectsText.summary(missing) == "");
    missing.add(elsewhere);
    assert(HolderLinux.MissingProjectsText.summary(missing) == "1 project isn't here yet…");
    missing.add(failed);
    assert(HolderLinux.MissingProjectsText.summary(missing) == "2 projects aren't here yet…");
}

internal void register_missing_projects_tests() {
    av_add_test("/app_views/missing_projects/bring_back", test_a_project_taken_off_this_device_can_be_brought_back);
    av_add_test("/app_views/missing_projects/remove", test_a_finished_project_can_be_removed_and_brought_back);
    av_add_test("/app_views/missing_projects/sync", test_a_project_without_its_cards_is_synced);
    av_add_test("/app_views/missing_projects/failures", test_what_went_wrong_is_said);
    av_add_test("/app_views/missing_projects/not_fetched",
                test_a_project_whose_cards_cannot_be_fetched_is_not_opened);
    av_add_test("/app_views/missing_projects/reasons", test_each_reason_says_what_to_do);
}

}
