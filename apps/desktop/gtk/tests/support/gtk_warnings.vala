using GLib;

namespace HolderLinuxTests {

// Warnings still fail the test that logs them, but for some GTK logs by itself. GTK 4.14 logs the first
// when a dialog with a field closes.
internal void fail_on_warnings() {
    Log.set_always_fatal(LogLevelFlags.LEVEL_ERROR);
    Log.set_writer_func((level, fields) => {
        var message = "";
        foreach (var field in fields) {
            if (field.key == "MESSAGE" && field.length < 0) message = (string) field.value;
        }
        if ((level & (LogLevelFlags.LEVEL_WARNING | LogLevelFlags.LEVEL_CRITICAL)) != 0 &&
            !message.contains("did not receive a focus-out event") &&
            // GDK on a Mac, when a window is first shown, and GTK 4.24 on X11.
            !message.contains("gdk_frame_timings_presented() called on skipped frame") &&
            !message.contains("gdk_frame_timings_submitted() called on submitted frame")) {
            Test.fail();
        }
        return Log.writer_default(level, fields);
    });
    // Holder's own warnings, and GLib's checks of arguments, would otherwise go past the function above.
    Log.set_default_handler((domain, level, message) => Log.default_handler(domain, level, message));
}

}
