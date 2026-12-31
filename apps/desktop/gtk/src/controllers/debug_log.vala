namespace HolderLinux {

// What Holder has been doing since it started, line by line. About Holder → Troubleshooting shows it.
public class DebugLog : Object {
    public Gtk.TextBuffer buffer { get; private set; }
    private ActivityLogStore? activity_log_store = null;
    private ulong cleared_handler_id = 0;
    private string last_line = "";
    private int times = 0;
    // Where the last line ends, without its count.
    private int last_end = 0;

    construct {
        buffer = new Gtk.TextBuffer(null);
    }

    public void append(string line) {
        Gtk.TextIter end;
        // The same thing again and again would hide the rest.
        if (times > 0 && line == last_line) {
            times++;
            Gtk.TextIter start;
            buffer.get_iter_at_offset(out start, last_end);
            buffer.get_end_iter(out end);
            buffer.delete(ref start, ref end);
            buffer.insert(ref start, " (×%d, last %s)\n".printf(times, now()), -1);
            return;
        }
        buffer.get_end_iter(out end);
        buffer.insert(ref end, "[%s] %s".printf(now(), line), -1);
        last_line = line;
        times = 1;
        last_end = end.get_offset();
        buffer.insert(ref end, "\n", -1);
    }

    private static string now() {
        return new DateTime.now_local().format("%H:%M:%S");
    }

    public string text() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        return buffer.get_text(start, end, false);
    }

    public void clear() {
        if (activity_log_store != null) {
            ((!) activity_log_store).clear();
            return;
        }
        empty();
    }

    // Clearing the activity log clears this too. Only the one bound last counts.
    public void bind_activity_log(ActivityLogStore store) {
        if (activity_log_store != null) ((!) activity_log_store).disconnect(cleared_handler_id);
        activity_log_store = store;
        cleared_handler_id = store.cleared.connect(empty);
    }

    private void empty() {
        buffer.set_text("", -1);
        times = 0;
    }
}

}
