using GLib;

namespace HolderLinuxTests {

private void test_starts_unset_and_persists_zero() {
    foreach (var panel in new HolderLinux.WorkspacePanel[] {
        HolderLinux.WorkspacePanel.AI_PANEL, HolderLinux.WorkspacePanel.ASSET_PREVIEW,
        HolderLinux.WorkspacePanel.CARD_DETAILS
    }) {
        var tracker = new HolderLinux.PanelWidthTracker(panel);
        assert(tracker.last_width == -1);
        assert(!tracker.user_set);
        assert(tracker.width_for_persist() == 0);
    }
}

private void test_set_width_clamps_per_panel_and_zero_resets() {
    var ai = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.AI_PANEL);
    ai.set_width(10);
    assert(ai.last_width == HolderLinux.WorkspaceLayout.clamp_ai_panel_width(10));
    assert(ai.user_set);
    ai.set_width(100000);
    assert(ai.last_width == HolderLinux.WorkspaceLayout.clamp_ai_panel_width(100000));
    assert(ai.width_for_persist() == ai.last_width);
    ai.set_width(0);
    assert(ai.last_width == -1);
    assert(!ai.user_set);
    assert(ai.width_for_persist() == 0);
    ai.set_width(-7);
    assert(!ai.user_set);

    var preview = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.ASSET_PREVIEW);
    preview.set_width(10);
    assert(preview.last_width == HolderLinux.WorkspaceLayout.clamp_asset_preview_width(10));
    // The two panels have different minimums, so each tracker must use its own clamp.
    assert(HolderLinux.WorkspaceLayout.clamp_asset_preview_width(10)
           != HolderLinux.WorkspaceLayout.clamp_ai_panel_width(10));
}

private void test_a_dragged_width_is_remembered_within_limits() {
    var tracker = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.AI_PANEL);
    tracker.on_dragged_to(0);
    tracker.on_dragged_to(-10);
    assert(!tracker.user_set);

    tracker.on_dragged_to(500);
    assert(tracker.user_set && tracker.width_for_persist() == 500);
    tracker.on_dragged_to(5000);
    assert(tracker.width_for_persist() == 720);
}

private void test_wanted_width_is_the_dragged_one_or_a_default() {
    var ai = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.AI_PANEL);
    var preview = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.ASSET_PREVIEW);
    var details = new HolderLinux.PanelWidthTracker(HolderLinux.WorkspacePanel.CARD_DETAILS);
    assert(ai.wanted_width(1400) == HolderLinux.WorkspaceLayout.default_ai_panel_width(1400));
    assert(preview.wanted_width(1400) == HolderLinux.WorkspaceLayout.default_asset_preview_width(1400));
    assert(details.wanted_width(1400) == HolderLinux.WorkspaceLayout.default_card_details_width());
    ai.set_width(600);
    preview.set_width(500);
    details.set_width(400);
    assert(ai.wanted_width(1400) == 600);
    assert(preview.wanted_width(1400) == 500);
    assert(details.wanted_width(1400) == 400);
}

private void test_toolbox_position_stays_within_bounds() {
    // The panel trackers share WorkspaceLayout with the toolbox split.
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(1000, 100, 900) == 600);
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(1000, 700, 900) == 700);
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(1000, 100, 300) == 300);
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/panel-width-tracker/starts-unset", test_starts_unset_and_persists_zero);
    Test.add_func("/holder/panel-width-tracker/set-width-clamps-and-resets",
                  test_set_width_clamps_per_panel_and_zero_resets);
    Test.add_func("/holder/panel-width-tracker/dragged",
                  test_a_dragged_width_is_remembered_within_limits);
    Test.add_func("/holder/panel-width-tracker/wanted-width",
                  test_wanted_width_is_the_dragged_one_or_a_default);
    Test.add_func("/holder/panel-width-tracker/toolbox-position",
                  test_toolbox_position_stays_within_bounds);
    return Test.run();
}

}
