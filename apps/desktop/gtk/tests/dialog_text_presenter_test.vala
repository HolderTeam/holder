using GLib;

namespace HolderLinuxTests {

private void test_update_prompt_body_names_both_versions() {
    assert(HolderLinux.DialogTextPresenter.update_prompt_body("Bug fixes.", "1.2.0", "1.1.0") ==
           "Bug fixes.\n\nHolder 1.2.0 is available. You are running 1.1.0.");
}

private void test_card_dialog_bodies() {
    assert(HolderLinux.DialogTextPresenter.move_to_trash_body("My \"Card\"") ==
           "Move \"My \"Card\"\" to Trash?\n\nYou can restore it from the Trash tool.");
    assert(HolderLinux.DialogTextPresenter.move_to_trash_with_children_body("Plan", 1) ==
           "Move \"Plan\" to Trash?\n\nThe card or chat inside it can move up a level to take its place, or go to "
           + "Trash with it, together with anything inside them.\n\nYou can restore cards from the "
           + "Trash tool, one at a time.");
    assert(HolderLinux.DialogTextPresenter.move_to_trash_with_children_body("Plan", 3)
           .contains("The 3 cards and chats inside it can move up a level"));
    assert(HolderLinux.DialogTextPresenter.create_linked_card_body("Roadmap") ==
           "No card matches [[Roadmap]] in this project.");
}

private void test_move_to_project_texts() {
    assert(HolderLinux.DialogTextPresenter.move_to_project_body("Plan", 0, false) == "Where should \"Plan\" go?");
    var shared = HolderLinux.DialogTextPresenter.move_to_project_body("Plan", 2, true);
    assert(shared.has_prefix("Where should \"Plan\" and the cards inside it go?"));
    assert(shared.contains("Anyone who shares this project"));
}

public static int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/holder/dialog-text/update-prompt-body", test_update_prompt_body_names_both_versions);
    Test.add_func("/holder/dialog-text/card-dialog-bodies", test_card_dialog_bodies);
    Test.add_func("/holder/dialog-text/move-to-project", test_move_to_project_texts);
    return Test.run();
}

}
