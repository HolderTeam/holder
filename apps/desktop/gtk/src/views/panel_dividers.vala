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
        return Gtk.SizeRequestMode.CONSTANT_SIZE;
    }

    public override void measure(Gtk.Orientation orientation, int for_size,
                                 out int minimum, out int natural,
                                 out int minimum_baseline, out int natural_baseline) {
        // Not for a given width: dividers would be guessed for it, some leaving a panel too narrow.
        content.measure(orientation, -1, out minimum, out natural,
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

}
