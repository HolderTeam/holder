using GLib;

namespace HolderLinuxTests {

private class SaveFixture : Object {
    public MainControllerFakeApi api { get; private set; }
    public FakeEditorRecoveryDraftService drafts { get; private set; }
    public TestScheduler scheduler = new TestScheduler();
    public MainControllerTestHarness harness;
    public HolderLinux.MainController controller;
    public Gee.ArrayList<string> errors = new Gee.ArrayList<string>();
    public Gee.ArrayList<string> toasts = new Gee.ArrayList<string>();
    public Gee.ArrayList<string> statuses = new Gee.ArrayList<string>();
    public int tag_signals = 0;
    public int last_tag_count = -1;

    public SaveFixture(Settings? settings = null) {
        api = new MainControllerFakeApi();
        drafts = new FakeEditorRecoveryDraftService();
        harness = new MainControllerTestHarness(
            api, scheduler, new FakeClock(), null, null, true, drafts, null, settings
        );
        controller = harness.controller;
        controller.error_reported.connect((title, details) => { errors.add(title); });
        controller.toast_requested.connect((message) => { toasts.add(message); });
        controller.status_changed.connect((text) => { statuses.add(text); });
        controller.validated_tag_occurrences_changed.connect((occurrences) => {
            tag_signals++;
            last_tag_count = occurrences.length;
        });
    }

    public void load_card() {
        bool reload_done = false;
        controller.reload_everything.begin((obj, res) => {
            controller.reload_everything.end(res);
            reload_done = true;
        });
        assert(wait_for_condition(() => reload_done));
        assert(controller.get_current_project() != null);
        harness.card_selection.set_selected_index(0);
        bool load_done = false;
        controller.load_card_by_id.begin("c1", true, (obj, res) => {
            controller.load_card_by_id.end(res);
            load_done = true;
        });
        assert(wait_for_condition(() => load_done));
        assert(controller.get_current_card() != null);
    }

    public void type(string text) {
        harness.editor_text.value = text;
        controller.on_editor_content_changed();
    }

    public bool save_now() {
        bool done = false;
        bool result = false;
        controller.save_now.begin((obj, res) => {
            result = controller.save_now.end(res);
            done = true;
        });
        assert(wait_for_condition(() => done));
        return result;
    }

    public void autosave() {
        bool done = false;
        controller.autosave_current_card.begin((obj, res) => {
            controller.autosave_current_card.end(res);
            done = true;
        });
        assert(wait_for_condition(() => done));
    }

    public void flush_before_navigation() {
        bool done = false;
        controller.save_before_navigation.begin((obj, res) => {
            controller.save_before_navigation.end(res);
            done = true;
        });
        assert(wait_for_condition(() => done));
    }
}

private void test_save_now_without_changes_toasts_saved() {
    var f = new SaveFixture();
    f.load_card();

    assert(f.save_now());
    assert(f.toasts.contains("Card saved"));
    assert(f.api.update_card_calls == 0);
}

private void test_save_now_reports_recovery_failure_once_and_still_saves() {
    var f = new SaveFixture();
    f.load_card();
    f.drafts.fail_save = true;

    f.type("# Changed\n\nText");
    assert(f.save_now());
    assert(f.api.update_card_calls == 1);
    assert(f.errors.contains("Could not create a recovery copy"));

    var reported = f.errors.size;
    f.type("# Changed again\n\nText");
    f.autosave();
    assert(f.api.update_card_calls == 2);
    assert(f.errors.size == reported);
}

private void test_save_now_backend_failure_keeps_recovery_copy_and_says_so() {
    var f = new SaveFixture();
    f.load_card();
    f.api.fail_update_card = true;

    f.type("# Changed\n\nText");
    assert(!f.save_now());
    assert(f.drafts.save_calls >= 1);
    assert(f.toasts.contains("The backend did not respond; your recovery copy is safe on this device."));
    assert(f.controller.has_pending_autosave_retry());
}

private void test_save_now_during_in_flight_save_is_queued() {
    var f = new SaveFixture();
    f.load_card();

    bool inner_started = false;
    bool inner_done = false;
    bool inner_result = true;
    f.api.update_card_before_complete_hook = (card_id) => {
        if (inner_started) {
            return;
        }
        inner_started = true;
        f.controller.save_now.begin((obj, res) => {
            inner_result = f.controller.save_now.end(res);
            inner_done = true;
        });
    };

    f.type("# Changed\n\nText");
    assert(f.save_now());
    assert(inner_done);
    assert(!inner_result);
    assert(f.statuses.contains("Saving..."));
    assert(f.api.update_card_calls == 1);
}

private void test_explicit_save_cancels_pending_autosave() {
    var f = new SaveFixture();
    f.load_card();

    var draft = new HolderLinux.EditorRecoveryDraft("c1", "p1", "Recovered", "# Recovered\n\nText", 5);
    f.controller.restore_recovery_draft(draft);
    assert(f.save_now());
    assert(f.api.last_updated_content == "# Recovered\n\nText");
    f.scheduler.run_all_once();
    assert(f.api.update_card_calls == 1);
}

private void test_no_backend_saves_recovery_draft_locally() {
    var f = new SaveFixture();
    f.load_card();
    f.controller.api = null;

    f.type("# Offline\n\nText");
    f.autosave();
    assert(f.statuses.contains("Backend unavailable, saved recovery draft locally"));
    assert(f.drafts.drafts.has_key("c1"));
}

private void test_no_backend_and_recovery_write_failure_says_no_copy() {
    var f = new SaveFixture();
    f.load_card();
    f.controller.api = null;
    f.drafts.fail_save = true;

    f.type("# Offline\n\nText");
    f.autosave();
    assert(f.statuses.contains("Backend unavailable; no local recovery copy could be written"));
    assert(f.errors.contains("Could not create a recovery copy"));
}

private void test_no_backend_with_recovery_files_disabled_says_so() {
    var settings = new Settings("team.holder.Holder");
    settings.set_boolean("no-plaintext-recovery-files", true);
    var f = new SaveFixture(settings);
    f.load_card();
    f.controller.api = null;

    f.type("# Offline\n\nText");
    f.autosave();
    assert(f.statuses.contains("Backend unavailable; recovery files are disabled"));
    assert(f.drafts.save_calls == 0);
    assert(!f.controller.plaintext_recovery_enabled());
    settings.reset("no-plaintext-recovery-files");
}

private void test_failed_save_after_card_changed_does_not_schedule_retry() {
    var f = new SaveFixture();
    f.load_card();
    f.api.fail_update_card_after_hook = true;
    f.api.update_card_before_complete_hook = (card_id) => {
        f.controller.current_card = null;
    };

    f.type("# Changed\n\nText");
    f.autosave();
    assert(!f.controller.has_pending_autosave_retry());
}

private void test_successful_save_after_card_changed_skips_tag_refresh() {
    var f = new SaveFixture();
    f.load_card();
    f.api.update_card_before_complete_hook = (card_id) => {
        f.controller.current_card = null;
    };

    f.type("# Changed #tag\n\nText");
    f.autosave();
    assert(f.api.update_card_calls == 1);
    assert(f.tag_signals == 0);
}

private void test_saved_text_without_hash_clears_tag_occurrences() {
    var f = new SaveFixture();
    f.load_card();

    f.type("Plain text with no tags");
    f.autosave();
    assert(f.tag_signals == 1);
    assert(f.last_tag_count == 0);
}

private void test_tag_refresh_failure_keeps_current_occurrences() {
    var f = new SaveFixture();
    f.load_card();
    f.api.fail_get_card = true;

    f.type("# Title #tag");
    f.autosave();
    assert(f.api.update_card_calls == 1);
    assert(f.tag_signals == 1);
}

private void test_recovery_snapshot_failure_is_reported_once() {
    var f = new SaveFixture();
    f.load_card();
    f.drafts.fail_save = true;

    f.type("# Changed\n\nText");
    f.scheduler.run_all_once();
    assert(f.errors.size == 1);
    f.type("# Changed more\n\nText");
    f.scheduler.run_all_once();
    assert(f.errors.size == 1);
    assert(f.errors[0] == "Could not create a recovery copy");
}

private void test_flush_before_navigation_without_changes_returns_immediately() {
    var f = new SaveFixture();
    f.load_card();

    f.flush_before_navigation();
    assert(f.api.update_card_calls == 0);
}

private void test_flush_before_navigation_waits_for_in_flight_save() {
    var f = new SaveFixture();
    f.load_card();
    f.api.update_card_before_complete_hook = (card_id) => {};

    f.type("# Changed\n\nText");
    f.flush_before_navigation();
    assert(f.api.update_card_calls == 1);
    assert(!f.controller.is_editor_save_in_flight());
    assert(f.drafts.save_calls >= 1);
}

private void test_flush_before_navigation_reports_recovery_failure_and_still_saves() {
    var f = new SaveFixture();
    f.load_card();
    f.drafts.fail_save = true;

    f.type("# Changed\n\nText");
    f.flush_before_navigation();
    assert(f.errors.contains("Could not create a recovery copy"));
    assert(f.api.update_card_calls == 1);
}

private void test_tidy_text_and_plaintext_recovery_defaults() {
    var f = new SaveFixture();
    assert(f.controller.tidy_text_for_save("keep  \n") == "keep  \n");
    assert(f.controller.plaintext_recovery_enabled());
}

private void test_discard_recovery_draft_removes_or_reports_failure() {
    var f = new SaveFixture();
    f.drafts.drafts.set("c1", new HolderLinux.EditorRecoveryDraft("c1", "p1", "T", "# T", 1));

    f.controller.discard_recovery_draft("c1");
    assert(f.drafts.remove_calls == 1);
    assert(!f.drafts.drafts.has_key("c1"));

    f.drafts.fail_remove = true;
    f.controller.discard_recovery_draft("c1");
    assert(f.errors.contains("Could not discard recovery copy"));
}

private void test_inspect_recovery_draft_failure_is_reported() {
    var f = new SaveFixture();
    f.drafts.fail_load = true;

    f.controller.inspect_recovery_draft(new HolderLinux.CardDetail("c1", "p1", "T", "# T", 1));
    assert(f.errors.contains("Could not inspect recovery copy"));
}

private void test_restore_recovery_draft_for_another_card_is_ignored() {
    var f = new SaveFixture();
    f.load_card();
    var before = f.harness.editor_text.value;

    f.controller.restore_recovery_draft(
        new HolderLinux.EditorRecoveryDraft("other-card", "p1", "Other", "# Other", 1)
    );
    assert(f.harness.editor_text.value == before);
    assert(!f.controller.has_unsaved_editor_changes());
}

private void test_saves_from_the_revision_last_saved_or_read() {
    var f = new SaveFixture();
    f.load_card();
    var read = f.controller.get_current_card().revision;
    assert(read.has_prefix("read-"));

    f.type("# Changed\n\nText");
    f.autosave();
    assert(f.api.last_base_revision == read);
    f.type("# Changed again\n\nText");
    f.autosave();
    assert(f.api.last_base_revision == "saved-1");
    assert(f.api.keep_both_calls == 0 && f.api.merge_text_calls == 0);
}

private void test_a_title_changed_elsewhere_is_not_undone() {
    var f = new SaveFixture();
    f.load_card();
    f.type("# Heading\n\nBody");
    f.autosave();
    assert(f.api.last_title_was_sent);

    // Another app renames the card without changing its text, so the heading stays as it was.
    f.api.kept_title = "Renamed";
    f.type("# Heading\n\nBody, more");
    f.autosave();
    assert(!f.api.last_title_was_sent);
    assert(f.controller.get_current_card().title == "Renamed");
    f.type("# Heading\n\nBody, more still");
    f.autosave();
    assert(!f.api.last_title_was_sent);

    f.type("# New heading\n\nBody, more still");
    f.autosave();
    assert(f.api.last_title_was_sent);
    assert(f.controller.get_current_card().title == "New heading");
}

private void test_a_merged_save_shows_the_merged_text() {
    var f = new SaveFixture();
    f.load_card();
    f.api.returned_content = "# Mine\n\nTheirs";

    f.type("# Mine\n\nBody");
    assert(f.save_now());
    assert(f.harness.editor_text.value == "# Mine\n\nTheirs");
    assert(!f.controller.has_unsaved_editor_changes());
    assert(f.statuses.contains("Saved, with changes made elsewhere"));
    assert(f.api.merge_text_calls == 0);
}

private void test_typing_during_a_merged_save_is_merged_too() {
    var f = new SaveFixture();
    f.load_card();
    f.api.returned_content = "sent\ntheirs";
    f.api.update_card_before_complete_hook = (card_id) => {
        f.api.update_card_before_complete_hook = null;
        f.type("sent and typed\nold");
    };
    int asked = 0;
    f.api.merge_hook = (base_text, mine, theirs) => {
        assert(base_text == "sent\nold");
        assert(theirs == "sent\ntheirs");
        if (++asked == 1) {
            // More is typed while the daemon merges, so that merge is out of date.
            assert(mine == "sent and typed\nold");
            f.type("sent and typed more\nold");
            return "sent and typed\ntheirs";
        }
        assert(mine == "sent and typed more\nold");
        return "sent and typed more\ntheirs";
    };

    f.type("sent\nold");
    f.autosave();
    assert(asked == 2);
    assert(f.harness.editor_text.value == "sent and typed more\ntheirs");
    assert(f.controller.get_current_card().content == "sent\ntheirs");
    assert(f.controller.has_unsaved_editor_changes());

    f.autosave();
    assert(f.api.last_base_revision == "saved-1");
    assert(f.api.last_updated_content == "sent and typed more\ntheirs");
    assert(!f.controller.has_unsaved_editor_changes());
}

private void test_typing_that_clashes_with_a_merged_save_keeps_both() {
    var f = new SaveFixture();
    f.load_card();
    string? copy = null;
    f.controller.card_versions_kept.connect((project_id, card_id, copy_id) => {
        assert(project_id == "p1" && card_id == "c1");
        copy = copy_id;
    });
    f.api.returned_content = "sent\ntheirs";
    f.api.update_card_before_complete_hook = (card_id) => {
        f.api.update_card_before_complete_hook = null;
        f.type("sent\nmine");
    };

    f.type("sent\nold");
    f.autosave();
    // The version replaced is the merged one just returned, not whatever is there by now.
    assert(f.api.last_replaced_revision == "saved-1");
    assert(f.api.last_kept_content == "sent\nmine");
    assert(copy == "c-copy");
    assert(f.harness.editor_text.value == "sent\nmine");
    assert(!f.controller.has_unsaved_editor_changes());

    f.type("sent\nmine, more");
    f.autosave();
    assert(f.api.last_base_revision == "kept-1");
}

private void test_a_clashing_save_keeps_both() {
    var f = new SaveFixture();
    f.load_card();
    int copies = 0;
    f.controller.card_versions_kept.connect(() => { copies++; });
    f.api.clash_next_update = true;
    f.api.keep_both_clashes = 1;

    f.type("Mine");
    var reads = f.api.get_card_calls;
    assert(f.save_now());
    // The card moved on once more, so it was read again before being replaced.
    assert(f.api.get_card_calls == reads + 2);
    assert(f.api.keep_both_calls == 2);
    assert(f.api.last_replaced_revision == "read-%d".printf(reads + 2));
    assert(f.api.last_kept_content == "Mine");
    assert(copies == 1);
    assert(f.harness.editor_text.value == "Mine");
    assert(f.errors.is_empty);
}

private void test_keeping_both_versions_sends_the_title_the_other_one_changed() {
    var f = new SaveFixture();
    f.load_card();
    f.api.clash_next_update = true;
    f.api.content_elsewhere = "# New\n\nBody";
    f.api.kept_title = "New";
    f.type("# Card 1\n\nBody, mine");
    assert(f.save_now());
    assert(f.api.last_title_was_sent);
    assert(f.controller.get_current_card().title == "Card 1");

    // Renamed without changing its text, which a clash elsewhere in the text doesn't undo.
    f.api.clash_next_update = true;
    f.api.content_elsewhere = "# Card 1\n\nBody, theirs";
    f.api.kept_title = "Renamed";
    f.type("# Card 1\n\nBody, mine again");
    assert(f.save_now());
    assert(!f.api.last_title_was_sent);
    assert(f.controller.get_current_card().title == "Renamed");
}

private void test_a_clash_that_cannot_be_settled_is_tried_again() {
    var f = new SaveFixture();
    f.load_card();
    var read = f.controller.get_current_card().revision;
    f.api.clash_next_update = true;
    f.api.keep_both_clashes = 3;

    f.type("# Mine");
    assert(!f.save_now());
    assert(f.api.keep_both_calls == 3);
    assert(f.controller.has_unsaved_editor_changes());
    assert(f.controller.has_pending_autosave_retry());
    assert(f.controller.get_current_card().revision == read);
}

private void test_a_failed_merge_leaves_the_editor_and_its_base_alone() {
    var f = new SaveFixture();
    f.load_card();
    var read = f.controller.get_current_card().revision;
    f.api.returned_content = "sent\ntheirs";
    f.api.fail_keep_both = true;
    f.api.update_card_before_complete_hook = (card_id) => {
        f.api.update_card_before_complete_hook = null;
        f.type("sent\nmine");
    };

    f.type("sent\nold");
    f.autosave();
    assert(f.harness.editor_text.value == "sent\nmine");
    assert(f.controller.has_unsaved_editor_changes());
    // Not the returned revision: the editor never took those changes in.
    assert(f.controller.get_current_card().revision == read);
    assert(f.controller.has_pending_autosave_retry());
}

private void test_trailing_space_being_typed_does_not_clash() {
    var settings = new Settings.with_backend("team.holder.Holder", SettingsBackend.memory_settings_backend_new());
    settings.set_boolean("preserve-trailing-whitespace", false);
    var f = new SaveFixture(settings);
    f.load_card();
    f.api.returned_content = "theirs";

    f.type("mine ");
    f.autosave();
    assert(f.api.last_updated_content == "mine");
    assert(f.api.keep_both_calls == 0);
    assert(f.harness.editor_text.value == "theirs");
}

private void test_a_project_can_keep_its_trailing_spaces() {
    var settings = new Settings.with_backend("team.holder.Holder", SettingsBackend.memory_settings_backend_new());
    var f = new SaveFixture(settings);
    f.load_card();
    var project_id = ((!) f.controller.get_current_card()).project_id;
    HolderLinux.ProjectOverrides.set_boolean(settings, project_id, "preserve-trailing-whitespace", true);
    HolderLinux.ProjectOverrides.set_boolean(settings, "another", "no-plaintext-recovery-files", true);
    f.type("mine ");
    f.autosave();
    assert(f.api.last_updated_content == "mine ");
    assert(f.controller.plaintext_recovery_enabled());
    HolderLinux.ProjectOverrides.set_boolean(settings, project_id, "no-plaintext-recovery-files", true);
    assert(!f.controller.plaintext_recovery_enabled());
}

private void test_a_restored_draft_is_saved_from_its_own_revision() {
    var f = new SaveFixture();
    f.load_card();
    f.type("# Unsaved");
    f.scheduler.run_all_once();
    var draft = f.drafts.last_saved_draft;
    assert(draft != null && draft.base_revision.length > 0);

    // The card is read again later, when it has moved on.
    var g = new SaveFixture();
    g.api.get_card_calls = 40;
    g.load_card();
    assert(g.controller.get_current_card().revision != draft.base_revision);
    g.controller.restore_recovery_draft(draft);
    g.autosave();
    assert(g.api.last_base_revision == draft.base_revision);
    assert(g.api.last_updated_content == "# Unsaved");
}

private void test_resource_reference_snippets_for_missing_and_blank_kinds() {
    var f = new SaveFixture();
    var resource = new HolderLinux.ProjectResource("r1", "p1", "image", "", "Photo", null, 1, 2);
    resource.referenced_by_cards.add(new HolderLinux.ResourceCardReference(
        "card-1", "No kinds", 1, new Gee.ArrayList<string>()
    ));
    var blank_kinds = new Gee.ArrayList<string>();
    blank_kinds.add("");
    resource.referenced_by_cards.add(new HolderLinux.ResourceCardReference(
        "card-2", "Blank kind", 2, blank_kinds
    ));

    f.controller.show_resource_references(resource);
    var first = f.harness.search_store.get_item(0) as HolderLinux.SearchCardResult;
    var second = f.harness.search_store.get_item(1) as HolderLinux.SearchCardResult;
    assert(first != null && first.snippet == "Linked resource");
    assert(second != null && second.snippet == "Linked");
}

public static int main(string[] args) {
    Test.init(ref args);
    Log.set_always_fatal(LogLevelFlags.LEVEL_ERROR);

    Test.add_func("/editor_save/save_now_without_changes_toasts_saved",
                  test_save_now_without_changes_toasts_saved);
    Test.add_func("/editor_save/save_now_reports_recovery_failure_once_and_still_saves",
                  test_save_now_reports_recovery_failure_once_and_still_saves);
    Test.add_func("/editor_save/save_now_backend_failure_keeps_recovery_copy_and_says_so",
                  test_save_now_backend_failure_keeps_recovery_copy_and_says_so);
    Test.add_func("/editor_save/save_now_during_in_flight_save_is_queued",
                  test_save_now_during_in_flight_save_is_queued);
    Test.add_func("/editor_save/explicit_save_cancels_pending_autosave",
                  test_explicit_save_cancels_pending_autosave);
    Test.add_func("/editor_save/no_backend_saves_recovery_draft_locally",
                  test_no_backend_saves_recovery_draft_locally);
    Test.add_func("/editor_save/no_backend_and_recovery_write_failure_says_no_copy",
                  test_no_backend_and_recovery_write_failure_says_no_copy);
    Test.add_func("/editor_save/no_backend_with_recovery_files_disabled_says_so",
                  test_no_backend_with_recovery_files_disabled_says_so);
    Test.add_func("/editor_save/failed_save_after_card_changed_does_not_schedule_retry",
                  test_failed_save_after_card_changed_does_not_schedule_retry);
    Test.add_func("/editor_save/successful_save_after_card_changed_skips_tag_refresh",
                  test_successful_save_after_card_changed_skips_tag_refresh);
    Test.add_func("/editor_save/saved_text_without_hash_clears_tag_occurrences",
                  test_saved_text_without_hash_clears_tag_occurrences);
    Test.add_func("/editor_save/tag_refresh_failure_keeps_current_occurrences",
                  test_tag_refresh_failure_keeps_current_occurrences);
    Test.add_func("/editor_save/recovery_snapshot_failure_is_reported_once",
                  test_recovery_snapshot_failure_is_reported_once);
    Test.add_func("/editor_save/flush_before_navigation_without_changes_returns_immediately",
                  test_flush_before_navigation_without_changes_returns_immediately);
    Test.add_func("/editor_save/flush_before_navigation_waits_for_in_flight_save",
                  test_flush_before_navigation_waits_for_in_flight_save);
    Test.add_func("/editor_save/flush_before_navigation_reports_recovery_failure_and_still_saves",
                  test_flush_before_navigation_reports_recovery_failure_and_still_saves);
    Test.add_func("/editor_save/tidy_text_and_plaintext_recovery_defaults",
                  test_tidy_text_and_plaintext_recovery_defaults);
    Test.add_func("/editor_save/discard_recovery_draft_removes_or_reports_failure",
                  test_discard_recovery_draft_removes_or_reports_failure);
    Test.add_func("/editor_save/inspect_recovery_draft_failure_is_reported",
                  test_inspect_recovery_draft_failure_is_reported);
    Test.add_func("/editor_save/restore_recovery_draft_for_another_card_is_ignored",
                  test_restore_recovery_draft_for_another_card_is_ignored);
    Test.add_func("/editor_save/saves_from_the_revision_last_saved_or_read",
                  test_saves_from_the_revision_last_saved_or_read);
    Test.add_func("/editor_save/keeping_both_versions_sends_the_title_the_other_one_changed",
                  test_keeping_both_versions_sends_the_title_the_other_one_changed);
    Test.add_func("/editor_save/a_title_changed_elsewhere_is_not_undone",
                  test_a_title_changed_elsewhere_is_not_undone);
    Test.add_func("/editor_save/a_merged_save_shows_the_merged_text",
                  test_a_merged_save_shows_the_merged_text);
    Test.add_func("/editor_save/typing_during_a_merged_save_is_merged_too",
                  test_typing_during_a_merged_save_is_merged_too);
    Test.add_func("/editor_save/typing_that_clashes_with_a_merged_save_keeps_both",
                  test_typing_that_clashes_with_a_merged_save_keeps_both);
    Test.add_func("/editor_save/a_clashing_save_keeps_both",
                  test_a_clashing_save_keeps_both);
    Test.add_func("/editor_save/a_clash_that_cannot_be_settled_is_tried_again",
                  test_a_clash_that_cannot_be_settled_is_tried_again);
    Test.add_func("/editor_save/a_failed_merge_leaves_the_editor_and_its_base_alone",
                  test_a_failed_merge_leaves_the_editor_and_its_base_alone);
    Test.add_func("/editor_save/trailing_space_being_typed_does_not_clash",
                  test_trailing_space_being_typed_does_not_clash);
    Test.add_func("/editor_save/a_project_can_keep_its_trailing_spaces", test_a_project_can_keep_its_trailing_spaces);
    Test.add_func("/editor_save/a_restored_draft_is_saved_from_its_own_revision",
                  test_a_restored_draft_is_saved_from_its_own_revision);
    Test.add_func("/editor_save/resource_reference_snippets_for_missing_and_blank_kinds",
                  test_resource_reference_snippets_for_missing_and_blank_kinds);

    return Test.run();
}

}
