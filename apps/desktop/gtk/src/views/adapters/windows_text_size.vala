namespace HolderLinux {

// Windows tells GTK the font of its old dialogs, Segoe UI 9, which is 12 pixels high. Windows 11's own
// apps use 14, so this enlarges what Windows says by as much, and by more where the dots are so small
// that this would still be hard to read. Somebody who chose another font or larger text in Windows
// keeps that choice.
public class WindowsTextSize { // LCOV_EXCL_LINE: declaration-only coverage artifact
    private const double USUAL_POINTS = 9;
    // Dots per inch up to which 14 pixels are large enough. Ordinary screens have about 96, and a
    // 27-inch one with 4K has 163.
    private const double DENSE = 118;
    private const double MOST = 1.5;
    // So that everything still fits on a small screen.
    private const double WIDTH_FOR_USUAL_TEXT = 1200;

    public static void apply(Gtk.Settings settings, Gdk.Monitor? monitor) {
        var factor = monitor == null ? 1 : enlargement(
            ((!) monitor).geometry.width, ((!) monitor).geometry.height,
            ((!) monitor).width_mm, ((!) monitor).height_mm,
            settings.gtk_xft_dpi / (96.0 * Pango.SCALE)
        );
        settings.gtk_font_name = enlarged(settings.gtk_font_name, factor);
    }

    // [scaling] is how much Windows enlarges text already, such as 1.5 for 150%.
    internal static double enlargement(int width, int height, int width_mm, int height_mm, double scaling) {
        // Projectors, and some televisions, say they are 16 cm wide or nothing at all.
        var longer_mm = int.max(width_mm, height_mm);
        if (longer_mm <= 160 || scaling <= 0) return 1;
        var per_inch = int.max(width, height) * 25.4 / longer_mm;
        var wanted = double.min(per_inch / DENSE, width / WIDTH_FOR_USUAL_TEXT) / scaling;
        return wanted.clamp(1, MOST);
    }

    internal static string enlarged(string font, double factor) {
        var description = Pango.FontDescription.from_string(font);
        var pixels = description.get_size_is_absolute();
        var points = (double) description.get_size() / Pango.SCALE * (pixels ? 0.75 : 1);
        if (points <= 0) return font;
        // Text that was made larger in Windows needs that much less from here.
        var more = double.max(1, factor * double.min(1, USUAL_POINTS / points));
        // To half a point, as in the font chooser. Math.round would need the maths library on Linux.
        var size = (int) (points * 7 / 6 * more * 2 + 0.5) / 2.0;
        if (pixels) description.set_absolute_size(size * 4 / 3 * Pango.SCALE);
        else description.set_size((int) (size * Pango.SCALE));
        return description.to_string();
    }
}

}
