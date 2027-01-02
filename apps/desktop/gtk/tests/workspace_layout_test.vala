private void test_ai_panel_width_clamps_to_supported_range() {
    assert(HolderLinux.WorkspaceLayout.clamp_ai_panel_width(100) == 360);
    assert(HolderLinux.WorkspaceLayout.clamp_ai_panel_width(500) == 500);
    assert(HolderLinux.WorkspaceLayout.clamp_ai_panel_width(900) == 720);
}

private void test_default_ai_panel_width_uses_fraction_with_clamps() {
    assert(HolderLinux.WorkspaceLayout.default_ai_panel_width(1000) == 380);
    assert(HolderLinux.WorkspaceLayout.default_ai_panel_width(200) == 360);
    assert(HolderLinux.WorkspaceLayout.default_ai_panel_width(3000) == 720);
}

private void assert_plan(HolderLinux.SidePanels plan, bool stacked, int details, int preview, int ai) {
    assert(plan.stacked == stacked);
    assert(plan.details == details);
    assert(plan.preview == preview);
    assert(plan.ai == ai);
}

private void test_side_panels_get_the_width_they_want_when_there_is_room() {
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(2300, 240, 320, 700, 700), false, 320, 700, 700);
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(1000, 240, 0, 0, 500), false, 0, 0, 500);
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(1000, 240, 0, 0, 0), false, 0, 0, 0);
}

private void test_side_panels_shrink_before_they_share_a_column() {
    // 1050 for the panels: the preview gives way first, then the Intelligence panel.
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(1450, 240, 320, 490, 550), false, 320, 300, 430);
    // Then Card Details.
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(1350, 240, 320, 490, 550), false, 290, 300, 360);
}

private void test_side_panels_share_a_column_when_there_is_no_room() {
    var plan = HolderLinux.WorkspaceLayout.plan_side_panels(1100, 240, 320, 370, 420);
    assert_plan(plan, true, 320, 320, 380);
    assert(plan.beside_card() == 320);
    // The card gives up some of its comfort before a panel goes below its minimum.
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(910, 240, 320, 310, 360), true, 300, 300, 360);
    // Without the preview there is nothing to share with.
    assert_plan(HolderLinux.WorkspaceLayout.plan_side_panels(910, 240, 320, 0, 360), false, 280, 0, 360);
}

private void test_every_open_panel_shows_however_narrow_the_window() {
    foreach (var width in new int[] { 1300, 900, 700, 500, 300 }) {
        var plan = HolderLinux.WorkspaceLayout.plan_side_panels(width, 240, 320, 300, 360);
        assert(plan.details > 0 && plan.preview > 0 && plan.ai > 0);
        assert(width - plan.beside_card() - plan.ai >= 240);
    }
}

private void test_initial_terminal_position_uses_default_fraction() {
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(800, 0, 800) == 480);
}

private void test_initial_terminal_position_clamps_to_paned_bounds() {
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(800, 500, 900) == 500);
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(800, 0, 300) == 300);
    assert(HolderLinux.WorkspaceLayout.initial_terminal_position(800, 450, 200) == 450);
}

private void test_card_details_width() {
    assert(HolderLinux.WorkspaceLayout.clamp_card_details_width(100) == 280);
    assert(HolderLinux.WorkspaceLayout.clamp_card_details_width(400) == 400);
    assert(HolderLinux.WorkspaceLayout.clamp_card_details_width(900) == 600);
}

private void test_a_place_above_the_card() {
    assert(!HolderLinux.WorkspaceLayout.place_and_card_fit(439));
    assert(HolderLinux.WorkspaceLayout.place_and_card_fit(440));
    // A card page with large text.
    assert(!HolderLinux.WorkspaceLayout.place_and_card_fit(555, 336));
    assert(HolderLinux.WorkspaceLayout.place_and_card_fit(556, 336));
    assert(HolderLinux.WorkspaceLayout.place_height(1000, 0.4) == 400);
    // Neither gets too little to use.
    assert(HolderLinux.WorkspaceLayout.place_height(1000, 0.1) == 220);
    assert(HolderLinux.WorkspaceLayout.place_height(1000, 0.9) == 780);
    assert(HolderLinux.WorkspaceLayout.place_height(440, 0.9) == 220);
}

private void test_asset_preview_width() {
    assert(HolderLinux.WorkspaceLayout.clamp_asset_preview_width(100) == 300);
    assert(HolderLinux.WorkspaceLayout.clamp_asset_preview_width(500) == 500);
    assert(HolderLinux.WorkspaceLayout.clamp_asset_preview_width(1200) == 900);
    assert(HolderLinux.WorkspaceLayout.default_asset_preview_width(1200) == 408);
}

public int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/holder/workspace-layout/ai-panel-width-clamps", test_ai_panel_width_clamps_to_supported_range);
    Test.add_func("/holder/workspace-layout/default-ai-panel-width", test_default_ai_panel_width_uses_fraction_with_clamps);
    Test.add_func("/holder/workspace-layout/side-panels-room", test_side_panels_get_the_width_they_want_when_there_is_room);
    Test.add_func("/holder/workspace-layout/side-panels-shrink", test_side_panels_shrink_before_they_share_a_column);
    Test.add_func("/holder/workspace-layout/side-panels-stacked", test_side_panels_share_a_column_when_there_is_no_room);
    Test.add_func("/holder/workspace-layout/side-panels-narrow", test_every_open_panel_shows_however_narrow_the_window);
    Test.add_func("/holder/workspace-layout/initial-terminal-position-default", test_initial_terminal_position_uses_default_fraction);
    Test.add_func("/holder/workspace-layout/initial-terminal-position-clamps", test_initial_terminal_position_clamps_to_paned_bounds);
    Test.add_func("/holder/workspace-layout/place-above-card", test_a_place_above_the_card);
    Test.add_func("/holder/workspace-layout/card-details-width", test_card_details_width);
    Test.add_func("/holder/workspace-layout/asset-preview-width", test_asset_preview_width);

    return Test.run();
}
