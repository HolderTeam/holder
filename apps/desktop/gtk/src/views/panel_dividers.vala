namespace HolderLinux {

// Holds one widget and says when it is about to get another size, so that dividers inside can be
// placed for that size. GTK has no signal for it.
internal class SizeReporter : Gtk.Widget {
    private Gtk.Widget content;
    private int last_width = 0;
    private int last_height = 0;

    // While its content is laid out. A divider that moves then wasn't dragged.
    public bool laying_out { get; private set; default = false; }

    public signal void resizing(int width, int height);

    public SizeReporter(Gtk.Widget content) {
        this.content = content;
        content.set_parent(this);
        set_hexpand(true);
        set_vexpand(true);
    }

    public override void dispose() {
        if (content.get_parent() == this) {
            content.unparent();
        }
        base.dispose();
    }

    public override Gtk.SizeRequestMode get_request_mode() {
        return content.get_request_mode();
    }

    public override void measure(Gtk.Orientation orientation, int for_size,
                                 out int minimum, out int natural,
                                 out int minimum_baseline, out int natural_baseline) {
        content.measure(orientation, for_size, out minimum, out natural,
                        out minimum_baseline, out natural_baseline);
    }

    public override void size_allocate(int width, int height, int baseline) {
        laying_out = true;
        if (width != last_width || height != last_height) {
            last_width = width;
            last_height = height;
            resizing(width, height);
        }
        content.allocate(width, height, baseline, null);
        laying_out = false;
    }
}

// Holds a side panel. A divider can leave it less room than its content needs, and GTK complains
// when it measures content for too little. Here the content keeps its least width, cut off at the edge.
internal class PanelHolder : Gtk.Widget {
    private Gtk.Widget panel;

    public PanelHolder(Gtk.Widget panel) {
        this.panel = panel;
        panel.set_parent(this);
        set_overflow(Gtk.Overflow.HIDDEN);
        panel.bind_property("visible", this, "visible", BindingFlags.SYNC_CREATE);
    }

    public override void dispose() {
        if (panel.get_parent() == this) {
            panel.unparent();
        }
        base.dispose();
    }

    public override Gtk.SizeRequestMode get_request_mode() {
        return Gtk.SizeRequestMode.HEIGHT_FOR_WIDTH;
    }

    private int least_width() {
        int least;
        panel.measure(Gtk.Orientation.HORIZONTAL, -1, out least, null, null, null);
        return least;
    }

    public override void measure(Gtk.Orientation orientation, int for_size,
                                 out int minimum, out int natural,
                                 out int minimum_baseline, out int natural_baseline) {
        minimum_baseline = natural_baseline = -1;
        if (orientation == Gtk.Orientation.HORIZONTAL) {
            panel.measure(orientation, -1, null, out natural, null, null);
            minimum = 0;
            return;
        }
        var width = for_size < 0 ? -1 : int.max(for_size, least_width());
        panel.measure(orientation, width, out minimum, out natural, null, null);
    }

    public override void size_allocate(int width, int height, int baseline) {
        var panel_width = int.max(width, least_width());
        int least_height;
        panel.measure(Gtk.Orientation.VERTICAL, panel_width, out least_height, null, null, null);
        panel.allocate(panel_width, int.max(height, least_height), -1, null);
    }
}

}
