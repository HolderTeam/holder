namespace HolderLinux {

// While the cursor is in a terminal, the Ctrl keys are the shell's: Ctrl+R searches its history and
// Ctrl+Q lets its output go on. Holder's shortcuts would otherwise come first.
internal class ShellKeys : Object {
    public const string TERMINAL_ACTION = "win.toggle-terminal";

    private Gtk.Application app;
    // The shortcuts put aside, by action, with a space between them.
    private Gee.HashMap<string, string> aside = new Gee.HashMap<string, string>();

    public ShellKeys(Gtk.Application app) {
        this.app = app;
    }

    public void set_shell_has_cursor(bool has_cursor) {
        if (has_cursor == (aside.size > 0)) return;
        if (has_cursor) {
            foreach (var action in app.list_action_descriptions()) {
                if (action != TERMINAL_ACTION) put_aside(action);
            }
            return;
        }
        foreach (var entry in aside.entries) app.set_accels_for_action(entry.key, entry.value.split(" "));
        aside.clear();
    }

    private void put_aside(string action) {
        var all = app.get_accels_for_action(action);
        string[] kept = {};
        foreach (var accel in all) {
            // Not the ⌘ keys of a Mac, which mean nothing to a shell.
            var for_shell = accel.contains("<Control>") || accel.contains("<Primary>");
            if (!for_shell || accel.contains("<Meta>")) kept += accel;
        }
        if (kept.length == all.length) return;
        aside[action] = string.joinv(" ", all);
        app.set_accels_for_action(action, kept);
    }
}

}
