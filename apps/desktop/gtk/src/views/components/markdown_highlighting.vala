namespace HolderLinux {

// The Markdown colours and styles that cards and Assistant replies share.
internal class MarkdownHighlighting { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static void apply(GtkSource.Buffer buffer) {
        buffer.set_highlight_syntax(true);
        var lm = GtkSource.LanguageManager.get_default();
        var markdown = lm.get_language("holder-markdown");
        if (markdown == null) {
            markdown = lm.get_language("markdown"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: fallback for an install without Holder's Markdown language; the tests load the bundled one
        }
        if (markdown == null) {
            markdown = lm.guess_language("note.md", null); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: fallback for an install without Holder's Markdown language; the tests load the bundled one
        }
        if (markdown != null) {
            buffer.set_language(markdown);
        }
    }

    // The light or dark variant of a colour scheme, whichever the app is using now. A scheme without
    // that variant stays as it is.
    public static GtkSource.StyleScheme? matching_app(GtkSource.StyleScheme? scheme) {
        if (scheme == null) return null;
        var variant = ((!) scheme).get_metadata(
            Adw.StyleManager.get_default().dark ? "dark-variant" : "light-variant"
        );
        if (variant == null) return scheme;
        return GtkSource.StyleSchemeManager.get_default().get_scheme((!) variant) ?? scheme;
    }
}

}
