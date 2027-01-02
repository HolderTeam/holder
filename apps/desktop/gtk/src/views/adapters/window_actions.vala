namespace HolderLinux {

internal class WindowActionsAdapter : Object {
    private Gtk.Window parent;

    public WindowActionsAdapter(Gtk.Window parent) {
        this.parent = parent;
    }

    public PreferencesDialog show_preferences(GtkSource.Buffer editor_buffer,
                                              GtkSource.View editor_view,
                                              EditorSpellcheckController? editor_spellcheck,
                                              Settings? settings,
                                              EditorFontStyle editor_font_style,
                                              Adw.PreferencesPage? languages = null,
                                              Adw.PreferencesGroup[] sync_groups = {},
                                              Project[] projects = {},
                                              Adw.PreferencesPage? assistant = null,
                                              Adw.PreferencesPage? scripts = null) {
        var dialog = new PreferencesDialog(
            editor_buffer,
            editor_view,
            editor_spellcheck,
            settings,
            editor_font_style,
            null,
            languages,
            sync_groups,
            projects,
            assistant,
            scripts
        );
        dialog.present(parent);
        return dialog;
    }
}

}
