using GLib;

namespace HolderLinuxTests {

private class FakeProjectSettingsApi : MainControllerFakeApi, HolderLinux.IProjectSettingsApi {
    public bool included = false;
    public string? failure = null;
    public bool slow = false;
    public SourceFunc? finish_save = null;
    public int reads = 0;
    public Gee.ArrayList<string> writes = new Gee.ArrayList<string>();

    public async bool get_card_titles_in_git_history(string project_id) throws Error {
        reads++;
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        return included;
    }

    public async bool set_card_titles_in_git_history(string project_id, bool wanted) throws Error {
        writes.add("%s %s".printf(project_id, wanted ? "on" : "off"));
        if (slow) {
            finish_save = set_card_titles_in_git_history.callback;
            yield;
        }
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        included = wanted;
        return included;
    }
}

private HolderLinux.Project card_titles_project(string id, string privacy_mode = "encrypted_git") {
    return new HolderLinux.Project(id, "Garden", privacy_mode, "/tmp/garden", 1, 1, "git@example.com:a/garden.git");
}

private void test_card_titles_are_off_until_somebody_turns_them_on() {
    var api = new FakeProjectSettingsApi();
    var section = new HolderLinux.CardTitlesSection();
    section.set_api_client(api);
    section.set_project(card_titles_project("one"));
    av_settle();
    assert(section.widget.get_visible());
    assert(!section.row.get_active());
    assert(api.writes.size == 0); // Showing it isn't choosing it.

    section.row.set_active(true);
    av_settle();
    assert(api.writes.size == 1 && api.writes[0] == "one on");
    assert(section.row.get_active() && section.row.get_sensitive());

    // Another device turned it off, and the project was read again.
    api.included = false;
    section.set_project(card_titles_project("one"));
    av_settle();
    assert(!section.row.get_active());
    assert(api.writes.size == 1);
}

private void test_card_titles_go_back_when_they_cannot_be_saved() {
    var api = new FakeProjectSettingsApi();
    var section = new HolderLinux.CardTitlesSection();
    var errors = new Gee.ArrayList<string>();
    section.error_reported.connect((title, details) => { errors.add(details); });
    section.set_api_client(api);
    section.set_project(card_titles_project("one"));
    av_settle();
    api.failure = "The keyring is locked";
    section.row.set_active(true);
    av_settle();
    assert(errors.size == 1 && errors[0].contains("The keyring is locked"));
    assert(!section.row.get_active() && section.row.get_sensitive());
    assert(api.writes.size == 1);
}

private void test_card_titles_come_back_after_a_slow_save() {
    var api = new FakeProjectSettingsApi() { slow = true };
    var section = new HolderLinux.CardTitlesSection();
    section.set_api_client(api);
    section.set_project(card_titles_project("one"));
    av_settle();
    section.row.set_active(true);
    av_settle();
    // To another project and back, before it has saved.
    section.set_project(card_titles_project("plain", "plain"));
    section.set_project(card_titles_project("one"));
    av_settle();
    api.finish_save();
    av_settle();
    assert(section.widget.get_visible());
    assert(section.row.get_active() && section.row.get_sensitive());
    assert(api.writes.size == 1);
}

private void test_card_titles_are_only_offered_where_they_mean_something() {
    var api = new FakeProjectSettingsApi();
    var section = new HolderLinux.CardTitlesSection();
    section.set_api_client(api);
    section.set_project(card_titles_project("plain", "plain"));
    av_settle();
    assert(!section.widget.get_visible() && api.reads == 0);

    section.set_project(card_titles_project("one"));
    av_settle();
    assert(section.widget.get_visible());
    // One that waits for its first sync has no settings yet.
    api.failure = "waiting";
    section.set_project(card_titles_project("two"));
    av_settle();
    assert(!section.widget.get_visible());
    section.set_project(null);
    section.set_api_client(null);
    assert(!section.widget.get_visible());
}

internal void register_card_titles_tests() {
    av_add_test("/app_views/card_titles/off_by_default", test_card_titles_are_off_until_somebody_turns_them_on);
    av_add_test("/app_views/card_titles/failure", test_card_titles_go_back_when_they_cannot_be_saved);
    av_add_test("/app_views/card_titles/slow_save", test_card_titles_come_back_after_a_slow_save);
    av_add_test("/app_views/card_titles/where", test_card_titles_are_only_offered_where_they_mean_something);
}

}
