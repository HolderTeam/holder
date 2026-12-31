namespace HolderLinux {

[CCode (cname = "holder_qr_encode")]
private extern Bytes? qr_encode(string text, out int size);

// A QR code. Black on white whatever the theme, as not every reader takes the reverse.
internal class QrCode : Gtk.DrawingArea {
    // The empty border that readers need, in squares.
    private const int BORDER = 4;

    private Bytes? squares = null;
    private int size = 0;

    public bool has_code { get { return squares != null; } }

    public QrCode(string label) {
        Object(accessible_role: Gtk.AccessibleRole.IMG);
        update_property(Gtk.AccessibleProperty.LABEL, label, -1);
        set_size_request(340, 340);
        set_draw_func((area, cr, width, height) => { ((QrCode) area).render(cr, width, height); });
    }

    // Shows nothing for an empty text, or one that doesn't fit in a QR code.
    public void show_text(string text) {
        squares = text != "" ? qr_encode(text, out size) : null;
        queue_draw();
    }

    internal void render(Cairo.Context cr, int width, int height) {
        if (squares == null) return;
        // Whole pixels, so that the edges are sharp.
        var side = int.max(1, int.min(width, height) / (size + 2 * BORDER));
        var whole = side * (size + 2 * BORDER);
        cr.set_antialias(Cairo.Antialias.NONE);
        cr.translate((width - whole) / 2, (height - whole) / 2);
        cr.set_source_rgb(1, 1, 1);
        cr.rectangle(0, 0, whole, whole);
        cr.fill();
        cr.set_source_rgb(0, 0, 0);
        unowned uint8[] dark = ((!) squares).get_data();
        for (var y = 0; y < size; y++) {
            for (var x = 0; x < size; x++) {
                if (dark[y * size + x] == 1) cr.rectangle((x + BORDER) * side, (y + BORDER) * side, side, side);
            }
        }
        cr.fill();
    }
}

}
