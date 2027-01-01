using GLib;

namespace HolderLinuxTests {

private const Gdk.ModifierType CTRL = Gdk.ModifierType.CONTROL_MASK;
private const Gdk.ModifierType SHIFT = Gdk.ModifierType.SHIFT_MASK;
private const Gdk.ModifierType ALT = Gdk.ModifierType.ALT_MASK;
private const Gdk.ModifierType SUPER = Gdk.ModifierType.SUPER_MASK;
private const Gdk.ModifierType COMMAND = Gdk.ModifierType.META_MASK;

private void assert_accel(string accel, uint expected_key, Gdk.ModifierType expected_modifiers) {
    uint key;
    Gdk.ModifierType modifiers;
    assert(Gtk.accelerator_parse(accel, out key, out modifiers));
    assert(key == expected_key && modifiers == expected_modifiers);
}

private void test_the_main_key_is_command_on_a_mac_and_ctrl_elsewhere() {
    assert(HolderLinux.MainKey.mask(true) == COMMAND);
    assert(HolderLinux.MainKey.mask(false) == CTRL);
    assert(HolderLinux.MainKey.mask() == (HolderLinux.PLATFORM == "darwin" ? COMMAND : CTRL));

    assert(HolderLinux.MainKey.held(COMMAND | SHIFT, true) && !HolderLinux.MainKey.held(CTRL, true));
    assert(HolderLinux.MainKey.held(CTRL | SHIFT, false) && !HolderLinux.MainKey.held(COMMAND, false));
}

private void test_accelerators_use_the_main_key() {
    assert_accel(HolderLinux.MainKey.accel("<Shift>n", true), Gdk.Key.n, COMMAND | SHIFT);
    assert_accel(HolderLinux.MainKey.accel("<Shift>n", false), Gdk.Key.n, CTRL | SHIFT);

    var mac = HolderLinux.MainKey.find_replace_accels(true);
    assert(mac.length == 1);
    assert_accel(mac[0], Gdk.Key.f, COMMAND);
    var others = HolderLinux.MainKey.find_replace_accels(false);
    assert(others.length == 2);
    assert_accel(others[0], Gdk.Key.f, CTRL);
    assert_accel(others[1], Gdk.Key.h, CTRL);
}

private void test_one_table_of_keys_does_for_both() {
    assert(HolderLinux.MainKey.as_ctrl(COMMAND | SHIFT, true) == (CTRL | SHIFT));
    assert(HolderLinux.MainKey.as_ctrl(CTRL, true) == SUPER);
    assert(HolderLinux.MainKey.as_ctrl(COMMAND | CTRL | ALT, true) == (CTRL | SUPER | ALT));
    assert(HolderLinux.MainKey.as_ctrl(0, true) == 0);
    foreach (var state in new Gdk.ModifierType[] { 0, CTRL, CTRL | SHIFT, SUPER, COMMAND, CTRL | COMMAND }) {
        assert(HolderLinux.MainKey.as_ctrl(state, false) == state);
    }
}

private void test_ctrl_stays_the_terminals() {
    assert(HolderLinux.MainKey.held_in_terminal(COMMAND, true));
    foreach (var state in new Gdk.ModifierType[] { CTRL, CTRL | SHIFT, COMMAND | SHIFT, COMMAND | ALT, COMMAND | CTRL }) {
        assert(!HolderLinux.MainKey.held_in_terminal(state, true));
    }
    assert(HolderLinux.MainKey.held_in_terminal(CTRL | SHIFT, false));
    assert(!HolderLinux.MainKey.held_in_terminal(CTRL, false));
    assert(!HolderLinux.MainKey.held_in_terminal(COMMAND, false));
}

}

int main(string[] args) {
    Test.init(ref args);
    Test.add_func("/main_key/mask", HolderLinuxTests.test_the_main_key_is_command_on_a_mac_and_ctrl_elsewhere);
    Test.add_func("/main_key/accelerators", HolderLinuxTests.test_accelerators_use_the_main_key);
    Test.add_func("/main_key/one_table", HolderLinuxTests.test_one_table_of_keys_does_for_both);
    Test.add_func("/main_key/terminal", HolderLinuxTests.test_ctrl_stays_the_terminals);
    return Test.run();
}
