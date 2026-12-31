using GLib;

namespace HolderLinuxTests {

private HolderLinux.GitPushResult make_push(string status, string error_message = "") {
    return new HolderLinux.GitPushResult("p1", "git@x:y/z.git", "main", status, 0, 0, "abc", error_message, "");
}

// --- GitSyncOutcomes -----------------------------------------------------

private void test_outcomes_explain_incomplete_sync_and_reconciliation() {
    foreach (var status in new string[] { "remote_unset", "failed" }) {
        var pull = new HolderLinux.GitPullPhase(true, status, 0, 0, "");
        var result = HolderLinux.GitSyncOutcomes.for_sync_result(
            new HolderLinux.GitSyncResult(pull, false, make_push("not_attempted")));
        var explanation = status == "remote_unset"
            ? "No remote repository is configured." : "Pull status: failed.";
        assert(result.error_details == explanation + "\nNo push was attempted.");
    }

    var pull = new HolderLinux.GitPullPhase(true, "succeeded", 1, 1, "");
    var interrupted = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, false, make_push("not_attempted")));
    assert(interrupted.pull_succeeded);
    assert(interrupted.error_title == "Git push failed");
    assert(interrupted.error_details == "Pull succeeded. One local version was preserved as a conflict copy." +
           " One hidden card was made reachable.\nNo push was attempted.");

    var repaired = new HolderLinux.GitPullPhase(true, "succeeded", 0, 2, "");
    var result = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(repaired, true, make_push("up_to_date")));
    assert(result.toast_message == "Project synced. 2 hidden cards were made reachable.");
}

private HolderLinux.GitPullChanges make_changes(int merged, int kept, int restored, int copies, int repaired) {
    var changes = new HolderLinux.GitPullChanges();
    for (int i = 0; i < merged; i++) changes.merged_card_ids.add("m%d".printf(i));
    for (int i = 0; i < kept; i++) changes.kept_out_of_trash_card_ids.add("k%d".printf(i));
    for (int i = 0; i < restored; i++) changes.restored_from_trash_card_ids.add("r%d".printf(i));
    for (int i = 0; i < copies; i++) changes.conflict_copy_ids.add("c%d".printf(i));
    changes.hidden_cards_repaired = repaired;
    return changes;
}

private HolderLinux.ProjectSyncState reported_state(HolderLinux.GitPullChanges? changes, int64 at) {
    var state = new HolderLinux.ProjectSyncState();
    state.last_pull_changes = changes;
    state.last_pull_changes_at = at;
    return state;
}

private void test_outcomes_leave_a_pull_that_changed_something_to_its_report() {
    var pull = new HolderLinux.GitPullPhase(true, "succeeded", 1, 0, "");
    pull.changes = make_changes(0, 0, 0, 1, 0);
    var synced = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, true, make_push("pushed")));
    assert(synced.toast_message == "");
    assert(synced.error_title == "");
    assert(synced.pull_succeeded);

    // A failed push still explains the whole sync in its error.
    var failed = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, true, make_push("failed", "auth rejected")));
    assert(failed.error_details ==
           "Pull succeeded. One local version was preserved as a conflict copy.\nauth rejected");
}

private void test_pull_report_describes_every_change() {
    assert(HolderLinux.GitPullReportTracker.describe(make_changes(1, 0, 0, 0, 0)) ==
           "Pulled changes from another device: merged edits into 1 card.");
    assert(HolderLinux.GitPullReportTracker.describe(make_changes(2, 0, 0, 1, 0)) ==
           "Pulled changes from another device: merged edits into 2 cards and saved your version of a card as a copy.");
    assert(HolderLinux.GitPullReportTracker.describe(make_changes(0, 1, 2, 3, 1)) ==
           "Pulled changes from another device: kept 1 card you edited out of Trash, " +
           "brought back 2 cards you edited from Trash, saved your versions of 3 cards as copies " +
           "and made a hidden card reachable again.");
    assert(HolderLinux.GitPullReportTracker.describe(make_changes(0, 2, 1, 0, 4)) ==
           "Pulled changes from another device: kept 2 cards you edited out of Trash, " +
           "brought back 1 card you edited from Trash and made 4 hidden cards reachable again.");
}

private void test_pull_report_names_what_clashed() {
    var renamed = new HolderLinux.GitPullChanges();
    renamed.clashes.add(new HolderLinux.GitPullClash("project_settings", "Shopping", "name", false, "Food"));
    assert(!renamed.is_empty());
    assert(HolderLinux.GitPullReportTracker.describe(renamed) ==
           "Pulled changes from another device: kept its name for this project, “Shopping” instead of “Food”.");

    var one = new HolderLinux.GitPullChanges();
    one.clashes.add(new HolderLinux.GitPullClash("resource", "Book", "resource.label", false, "Ours", "a"));
    one.clashes.add(new HolderLinux.GitPullClash("resource", "Book", "resource.metadata.creator", false, "", "a"));
    one.clashes.add(new HolderLinux.GitPullClash("location", "Photos", "", true, "", "b"));
    assert(HolderLinux.GitPullReportTracker.describe(one) ==
           "Pulled changes from another device: kept its version of “Book” and kept “Photos” it had removed.");

    var many = new HolderLinux.GitPullChanges();
    many.clashes.add(new HolderLinux.GitPullClash("resource", "Book", "", false, "", "a"));
    many.clashes.add(new HolderLinux.GitPullClash("resource", "Film", "", false, "", "b"));
    many.clashes.add(new HolderLinux.GitPullClash("unknown", "", "", true, "", "c"));
    assert(HolderLinux.GitPullReportTracker.describe(many) ==
           "Pulled changes from another device: kept its version of 2 items and kept 1 item it had removed.");
    // Two AI messages have no label to tell them apart.
    many.clashes.add(new HolderLinux.GitPullClash("ai_data", "", "", true, "", "d"));
    assert(HolderLinux.GitPullReportTracker.describe(many).has_suffix("and kept 2 items it had removed."));
}

private void test_pull_report_offers_compare_for_one_copy_and_review_for_more() {
    var state = new HolderLinux.ProjectSyncState();
    state.conflict_copies.add(new HolderLinux.GitConflictCopy("c0", "Copy", "o0", "Original", false));
    state.conflict_copies.add(new HolderLinux.GitConflictCopy("c1", "Copy", "o1", "Trashed", true));

    var one = HolderLinux.GitPullReportTracker.notice_for(make_changes(0, 0, 0, 1, 0), state);
    assert(one.opens_comparison() && !one.opens_sync());
    assert(one.action_label == "Compare" && one.copy_id == "c0" && one.original_id == "o0");

    var many = HolderLinux.GitPullReportTracker.notice_for(make_changes(0, 0, 0, 2, 0), state);
    assert(many.opens_sync() && many.action_label == "Review");

    // The one copy's original is in Trash, or the copy is no longer listed: nothing to compare.
    var trashed = new HolderLinux.GitPullChanges();
    trashed.conflict_copy_ids.add("c1");
    assert(HolderLinux.GitPullReportTracker.notice_for(trashed, state).opens_sync());
    var gone = new HolderLinux.GitPullChanges();
    gone.conflict_copy_ids.add("c9");
    assert(HolderLinux.GitPullReportTracker.notice_for(gone, state).opens_sync());

    var merged = HolderLinux.GitPullReportTracker.notice_for(make_changes(1, 0, 0, 0, 0), state);
    assert(merged.action_label == "" && !merged.opens_comparison() && !merged.opens_sync());
}

private void test_pull_report_tracker_announces_each_new_report_once() {
    var tracker = new HolderLinux.GitPullReportTracker(100);
    assert(tracker.take("p1", reported_state(null, 0)) == null);
    assert(tracker.take("p1", reported_state(new HolderLinux.GitPullChanges(), 150)) == null);
    // Made before the app started.
    assert(tracker.take("p1", reported_state(make_changes(1, 0, 0, 0, 0), 99)) == null);

    var first = tracker.take("p1", reported_state(make_changes(1, 0, 0, 0, 0), 100));
    assert(first != null && first.message == "Pulled changes from another device: merged edits into 1 card.");
    assert(tracker.take("p1", reported_state(make_changes(1, 0, 0, 0, 0), 100)) == null);
    // Another project's reports are its own.
    assert(tracker.take("p2", reported_state(make_changes(1, 0, 0, 0, 0), 100)) != null);
    assert(tracker.take("p1", reported_state(make_changes(0, 1, 0, 0, 0), 120)) != null);
    assert(tracker.take("p1", reported_state(make_changes(0, 1, 0, 0, 0), 110)) == null);
}

private HolderLinux.ProjectSyncState pulled_state(int64 at) {
    return new HolderLinux.ProjectSyncState(null, null, at);
}

private void test_pull_watch_notices_pulls_that_moved_the_commit() {
    var watch = new HolderLinux.GitPullWatch(100);
    // Never pulled, or pulled before the window opened.
    assert(!watch.pulled_new_commits("p1", new HolderLinux.ProjectSyncState(), "r1"));
    assert(!watch.pulled_new_commits("p1", pulled_state(99), "r1"));

    // The first pull seen has nothing to compare with, so it counts.
    assert(watch.pulled_new_commits("p1", pulled_state(100), "r1"));
    // The same pull again.
    assert(!watch.pulled_new_commits("p1", pulled_state(100), "r2"));
    // A later pull that left the commit where it was brought nothing.
    assert(!watch.pulled_new_commits("p1", pulled_state(400), "r1"));
    // A later pull that moved it.
    assert(watch.pulled_new_commits("p1", pulled_state(700), "r2"));
    // An unknown commit counts, and is not compared with next time.
    assert(watch.pulled_new_commits("p1", pulled_state(1000), null));
    assert(watch.pulled_new_commits("p1", pulled_state(1300), "r2"));
    // Each project on its own.
    assert(watch.pulled_new_commits("p2", pulled_state(1300), "r2"));
}

private void test_outcomes_for_sync_result() {
    var pull = new HolderLinux.GitPullPhase(true, "succeeded", 0, 0, "");
    var pushed = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, true, make_push("pushed")));
    assert(pushed.toast_message == "Project synced.");
    assert(pushed.error_title == "");
    assert(pushed.pull_succeeded);

    var up_to_date = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, true, make_push("up_to_date")));
    assert(up_to_date.toast_message == "Project synced.");
    assert(up_to_date.pull_succeeded);

    var failed = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(pull, true, make_push("failed", "  auth rejected  ")));
    assert(failed.error_title == "Git push failed");
    assert(failed.error_details == "Pull succeeded.\nauth rejected");
    assert(failed.toast_message == "");
    assert(failed.pull_succeeded);

    var blocked = HolderLinux.GitSyncOutcomes.for_sync_result(
        new HolderLinux.GitSyncResult(
            new HolderLinux.GitPullPhase(true, "failed", 0, 0, "Cannot reach remote"),
            false, make_push("not_attempted")));
    assert(blocked.error_title == "Git pull failed");
    assert(blocked.error_details == "Cannot reach remote\nNo push was attempted.");
    assert(!blocked.pull_succeeded);
}

void assert_ranges(int[] actual, int[] expected) {
    assert(actual.length == expected.length);
    for (var i = 0; i < expected.length; i++) assert(actual[i] == expected[i]);
}

// Highlights must land on the lines core numbered, whatever line endings the card uses.
void test_conflict_line_ranges_follow_core_numbering() {
    assert_ranges(HolderLinux.ConflictLineRanges.of("one\ntwo\nthree", { 2, 3 }), { 4, 8, 8, 13 });
    // CRLF: the "\r" belongs to its line.
    assert_ranges(HolderLinux.ConflictLineRanges.of("one\r\ntwo\r\n", { 2, 3 }), { 5, 10, 10, 10 });
    // A lone "\r" and U+2029 do not end a line for core, though a GTK buffer breaks there.
    assert_ranges(HolderLinux.ConflictLineRanges.of("a\rb\nc", { 2 }), { 4, 5 });
    assert_ranges(HolderLinux.ConflictLineRanges.of("a\u2029b\nc", { 2 }), { 4, 5 });
    // Offsets count characters, not bytes.
    assert_ranges(HolderLinux.ConflictLineRanges.of("café\nnext", { 2 }), { 5, 9 });
    // Lines core could not have numbered are skipped.
    assert_ranges(HolderLinux.ConflictLineRanges.of("only", { 0, 2, 1 }), { 0, 4 });
}

string combine_plain(string a, int[] a_changed, string b, int[] b_changed) {
    return HolderLinux.ConflictCombiner.combine(a, a_changed, b, b_changed, false, "A", "B");
}

// Both versions, shared lines once, each clash with version a's lines first.
void test_conflict_combiner_keeps_both_versions() {
    // A clash in the middle.
    assert(combine_plain("one\ntwo\nthree", { 2 }, "one\nTWO\nthree", { 2 }) == "one\ntwo\nTWO\nthree");
    // At the start and at the end, with a trailing newline on both.
    assert(combine_plain("a\nb\nc\n", { 1, 3 }, "A\nb\nC\n", { 1, 3 }) == "a\nA\nb\nc\nC\n");
    // A line only one version has.
    assert(combine_plain("a\nc", {}, "a\nb\nc", { 2 }) == "a\nb\nc");
    // Several lines on one side against one on the other.
    assert(combine_plain("x\n1\n2\ny", { 2, 3 }, "x\nboth\ny", { 2 }) == "x\n1\n2\nboth\ny");
    // CRLF lines keep their "\r".
    assert(combine_plain("a\r\nb\r\n", { 2 }, "a\r\nB\r\n", { 2 }) == "a\r\nb\r\nB\r\n");
    // Nothing differs.
    assert(combine_plain("same\n", {}, "same\n", {}) == "same\n");
    // Empty versions.
    assert(combine_plain("", {}, "new", { 1 }) == "new");
    // Git conflict markers around each clash, with the labels given.
    assert(HolderLinux.ConflictCombiner.combine("one\ntwo\nthree", { 2 }, "one\nTWO\nthree", { 2 }, true,
                                                "this device", "another device") ==
           "one\n<<<<<<< this device\ntwo\n=======\nTWO\n>>>>>>> another device\nthree");
    assert(HolderLinux.ConflictCombiner.combine("a\nc", {}, "a\nb\nc", { 2 }, true, "A", "B") ==
           "a\n<<<<<<< A\n=======\nb\n>>>>>>> B\nc");
}

public static int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/git-sync-rules/outcomes/sync-result", test_outcomes_for_sync_result);
    Test.add_func("/git-sync-rules/outcomes/pull-changes-left-to-report",
                  test_outcomes_leave_a_pull_that_changed_something_to_its_report);
    Test.add_func("/git-sync-rules/pull-report/describes-every-change", test_pull_report_describes_every_change);
    Test.add_func("/git-sync-rules/pull-report/names-clashes", test_pull_report_names_what_clashed);
    Test.add_func("/git-sync-rules/pull-report/compare-or-review",
                  test_pull_report_offers_compare_for_one_copy_and_review_for_more);
    Test.add_func("/git-sync-rules/pull-watch/moved-commit",
                  test_pull_watch_notices_pulls_that_moved_the_commit);
    Test.add_func("/git-sync-rules/pull-report/each-report-once",
                  test_pull_report_tracker_announces_each_new_report_once);
    Test.add_func("/git-sync-rules/conflict-combiner/keeps-both-versions",
                  test_conflict_combiner_keeps_both_versions);
    Test.add_func("/git-sync-rules/conflict-line-ranges/core-numbering",
                  test_conflict_line_ranges_follow_core_numbering);
    Test.add_func("/git-sync-rules/outcomes/incomplete-and-reconciled",
                  test_outcomes_explain_incomplete_sync_and_reconciliation);

    return Test.run();
}

}
