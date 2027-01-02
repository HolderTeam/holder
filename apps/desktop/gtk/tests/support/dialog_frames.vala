using GLib;

namespace HolderLinuxTests {

internal void wait_for_dialog_open_frames(Adw.Dialog dialog) {
    // Libadwaita 1.5 on Ubuntu 24.04 can lose a synthetic close request before
    // the sheet opens. The macOS CI display can skip these frame callbacks.
    if (Environment.get_variable("HOLDER_DESKTOP_TEST_PLATFORM") == "darwin") return;
    int frames = 0;
    dialog.add_tick_callback((widget, clock) => ++frames < 2);
    assert(wait_for_condition(() => frames == 2));
}

}
