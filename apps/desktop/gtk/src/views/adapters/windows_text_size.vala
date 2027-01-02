namespace HolderLinux {

// Windows tells GTK the font of its old dialogs, Segoe UI 9, which is 12 pixels high. Windows 11's own
// apps use 14, so this enlarges what Windows says by as much. Somebody who chose another font or larger
// text in Windows keeps that choice.
public class WindowsTextSize { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static void apply(Gtk.Settings settings) {
        settings.gtk_font_name = enlarged(settings.gtk_font_name);
    }

    internal static string enlarged(string font) {
        var description = Pango.FontDescription.from_string(font);
        var size = description.get_size() * 7 / 6;
        if (description.get_size_is_absolute()) description.set_absolute_size(size);
        else if (size > 0) description.set_size(size);
        return description.to_string();
    }
}

}
