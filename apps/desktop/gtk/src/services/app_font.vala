namespace HolderLinux {

// The font of everything but the editor. See EditorFontStyle.follows_app for that.
public class AppFont { // LCOV_EXCL_LINE: declaration-only coverage artifact
    // Outside these, Preferences could be too small or too large to change it back.
    private const int LEAST_POINTS = 8;
    private const int MOST_POINTS = 24;

    public static void apply(Gtk.Settings settings, bool custom, string font) {
        settings.reset_property("gtk-font-name");
#if HOLDER_WINDOWS
        WindowsTextSize.apply(settings);
#endif
        if (custom) settings.gtk_font_name = usable(font, settings.gtk_font_name);
    }

    internal static string usable(string font, string otherwise) {
        var description = Pango.FontDescription.from_string(
            EditorFontStyle.canonical_font_description(font, otherwise)
        );
        // Three points are four pixels.
        var pixels = description.get_size_is_absolute();
        var point = pixels ? Pango.SCALE * 4 / 3.0 : Pango.SCALE;
        var size = ((double) description.get_size()).clamp(LEAST_POINTS * point, MOST_POINTS * point);
        if (pixels) description.set_absolute_size(size);
        else description.set_size((int) size);
        return description.to_string();
    }
}

}
