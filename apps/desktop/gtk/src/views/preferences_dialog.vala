namespace HolderLinux {

// The app's own settings. See docs/settings.md for where a new one goes.
public class PreferencesDialog : SettingsDialog {
    private GtkSource.Buffer editor_buffer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GtkSource.View editor_view; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IEditorSpellcheckPreference? editor_spellcheck; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Settings? settings; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private EditorFontStyle editor_font_style; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IFontPicker font_picker; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gee.HashMap<string, GtkSource.StyleSchemePreview> scheme_previews; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    internal Adw.SwitchRow custom_font_row { get; private set; }
    internal Adw.ActionRow custom_font_choice_row { get; private set; }
    internal Adw.SwitchRow inline_image_previews_row { get; private set; }
    internal Adw.SwitchRow no_plaintext_recovery_row { get; private set; }
    internal Adw.SwitchRow conflict_markers_row { get; private set; }

    private Project[] projects;

    public signal void inline_image_previews_changed(bool enabled);
    // To see what a project has differently.
    public signal void overrides_requested(string project_id);

    public PreferencesDialog(GtkSource.Buffer editor_buffer,
                             GtkSource.View editor_view,
                             IEditorSpellcheckPreference? editor_spellcheck,
                             Settings? settings,
                             EditorFontStyle editor_font_style,
                             IFontPicker? font_picker = null,
                             Adw.PreferencesPage? languages = null,
                             Adw.PreferencesGroup[] sync_groups = {},
                             Project[] projects = {},
                             Adw.PreferencesPage? assistant = null,
                             Adw.PreferencesPage? scripts = null) {
        base(PLATFORM == "darwin" ? "Settings" : "Preferences");
        this.projects = projects;
        this.font_picker = font_picker ?? new GtkFontPicker();
        this.editor_buffer = editor_buffer;
        this.editor_view = editor_view;
        this.editor_spellcheck = editor_spellcheck;
        this.settings = settings;
        this.editor_font_style = editor_font_style;
        this.scheme_previews = new Gee.HashMap<string, GtkSource.StyleSchemePreview>();
        add_category(build_appearance_page(), "Theme and font");
        add_category(build_editor_page(), "Display and whitespace");
        if (languages != null) add_category((!) languages, "Translation and scans");
        if (assistant != null) add_category((!) assistant, "Models and services");
        if (scripts != null) add_category((!) scripts, "Python");
        add_category(build_sync_page(sync_groups), "Safe copies and devices");
        add_category(build_privacy_page(), "Unsaved copies");
    }

    private static Adw.PreferencesPage new_page(string name, string title, string icon_name) {
        return new Adw.PreferencesPage() { name = name, title = title, icon_name = icon_name };
    }

    // Under a setting: the projects that have it differently, as changing it does nothing there.
    // They come and go with it, or they would seem to belong to the setting above.
    private void add_overrides(Adw.PreferencesGroup group, Gtk.Widget setting, string key) {
        if (settings == null) return;
        foreach (var project in projects) {
            if (!ProjectOverrides.has((!) settings, project.project_id, key)) continue;
            var on = ProjectOverrides.get_boolean((!) settings, project.project_id, key);
            var row = new ProjectOverrideRow(project, on ? "On" : "Off");
            row.activated.connect(show_overrides_of);
            setting.bind_property("visible", row, "visible", BindingFlags.SYNC_CREATE);
            group.add(row);
        }
    }

    private void show_overrides_of(Adw.ActionRow row) {
        overrides_requested(((ProjectOverrideRow) row).project_id);
    }

    // Handlers take their row from the signal rather than capturing it: a closure capturing a local
    // holds the dialog as well, and the row that keeps the closure belongs to the dialog, so a
    // dialog opened and closed would never be freed. Handlers that use only the dialog's own
    // members are connected without holding it.
    private Adw.PreferencesPage build_appearance_page() {
        var page = new_page("appearance", "Appearance", "applications-graphics-symbolic");

        var style_group = new Adw.PreferencesGroup();
        style_group.set_title("Style");

        var variant_model = new Gtk.StringList(null);
        variant_model.append("Follow System");
        variant_model.append("Force Light");
        variant_model.append("Force Dark");

        var variant_row = new Adw.ComboRow();
        variant_row.set_title("Theme");
        variant_row.set_model(variant_model);
        Gtk.Expression variant_expression = new Gtk.PropertyExpression(typeof(Gtk.StringObject), null, "string");
        variant_row.set_expression(variant_expression);
        variant_row.set_selected(current_variant_index());
        variant_row.notify["selected"].connect((row, pspec) => {
            var scheme = index_to_color_scheme(((Adw.ComboRow) row).get_selected());
            Adw.StyleManager.get_default().set_color_scheme(scheme);
            if (settings != null) {
                settings.set_string(AppSettings.KEY_STYLE_VARIANT, AppSettings.color_scheme_to_key(scheme));
            }
        });
        style_group.add(variant_row);

        page.add(style_group);

        var scheme_group = new Adw.PreferencesGroup();
        scheme_group.set_title("Editor Theme");
        scheme_group.set_description("Pick the syntax highlighting theme used by the editor.");

        var flowbox = new Gtk.FlowBox();
        flowbox.set_selection_mode(Gtk.SelectionMode.NONE);
        flowbox.set_valign(Gtk.Align.START);
        flowbox.set_max_children_per_line(3);
        flowbox.set_row_spacing(8);
        flowbox.set_column_spacing(8);
        flowbox.set_margin_top(8);
        flowbox.set_margin_bottom(8);

        populate_style_schemes(flowbox);
        // The default theme changes with the style variant above.
        editor_buffer.notify["style-scheme"].connect(sync_selected_style_scheme);

        scheme_group.add(flowbox);

        page.add(scheme_group);

        build_font_group(page);
        return page;
    }

    private Adw.PreferencesPage build_editor_page() {
        var page = new_page("editor", "Editor", "document-edit-symbolic");
        var editor_group = new Adw.PreferencesGroup();
        editor_group.set_title("Display");

        var line_numbers_row = new Adw.SwitchRow();
        line_numbers_row.set_title("Hide line numbers");
        line_numbers_row.set_active(
            settings != null
                ? settings.get_boolean(AppSettings.KEY_HIDE_LINE_NUMBERS)
                : !editor_view.get_show_line_numbers()
        );
        line_numbers_row.notify["active"].connect((row, pspec) => {
            var hidden = ((Adw.SwitchRow) row).get_active();
            editor_view.set_show_line_numbers(!hidden);
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_HIDE_LINE_NUMBERS, hidden);
            }
        });
        editor_group.add(line_numbers_row);
        add_overrides(editor_group, line_numbers_row, AppSettings.KEY_HIDE_LINE_NUMBERS);

        var formatting_row = new Adw.SwitchRow() {
            title = "Hide the formatting buttons", subtitle = "The keyboard shortcuts still work.",
            active = settings != null && settings.get_boolean(AppSettings.KEY_HIDE_FORMATTING_BUTTONS)
        };
        formatting_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_HIDE_FORMATTING_BUTTONS, ((Adw.SwitchRow) row).get_active());
            }
        });
        editor_group.add(formatting_row);

        inline_image_previews_row = new Adw.SwitchRow();
        inline_image_previews_row.set_title("Show inline image previews");
        inline_image_previews_row.set_subtitle(
            "Display referenced images inside the editor. Spell checking pauses on cards with previews."
        );
        inline_image_previews_row.set_active(
            settings != null
                ? settings.get_boolean(AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS)
                : false
        );
        inline_image_previews_row.notify["active"].connect(() => {
            var enabled = inline_image_previews_row.get_active();
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS, enabled);
            }
            inline_image_previews_changed(enabled);
        });
        editor_group.add(inline_image_previews_row);
        add_overrides(editor_group, inline_image_previews_row, AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS);

        var spell_row = new Adw.SwitchRow();
        spell_row.set_title("Turn off spell checking");
        if (settings != null) {
            spell_row.set_active(settings.get_boolean(AppSettings.KEY_TURN_OFF_SPELL_CHECKING));
        } else if (editor_spellcheck != null) {
            spell_row.set_active(!editor_spellcheck.requested_enabled);
        }
        if (editor_spellcheck == null || !editor_spellcheck.backend_available) {
            spell_row.set_sensitive(false);
            spell_row.set_subtitle("Spell checking backend is unavailable.");
        } else if (!editor_spellcheck.buffer_safe) {
            spell_row.set_subtitle("Spell checking is paused while inline images are displayed.");
        }
        spell_row.notify["active"].connect((row, pspec) => {
            var turned_off = ((Adw.SwitchRow) row).get_active();
            if (editor_spellcheck != null) {
                editor_spellcheck.set_enabled_preference(!turned_off);
            }
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_TURN_OFF_SPELL_CHECKING, turned_off);
            }
        });
        editor_group.add(spell_row);
        add_overrides(editor_group, spell_row, AppSettings.KEY_TURN_OFF_SPELL_CHECKING);
        page.add(editor_group);

        var whitespace_group = new Adw.PreferencesGroup();
        whitespace_group.set_title("Whitespace");

        var preserve_whitespace_row = new Adw.SwitchRow();
        preserve_whitespace_row.set_title("Preserve trailing whitespace");
        preserve_whitespace_row.set_subtitle("Keeps spaces and tabs at the ends of lines.");
        if (settings != null) {
            preserve_whitespace_row.set_active(
                settings.get_boolean(AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE)
            );
        }
        whitespace_group.add(preserve_whitespace_row);
        add_overrides(whitespace_group, preserve_whitespace_row, AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE);

        var trim_hard_breaks_row = new Adw.SwitchRow();
        trim_hard_breaks_row.set_title("Trim two-space hard breaks");
        trim_hard_breaks_row.set_subtitle("Two invisible trailing spaces can force a Markdown line break.");
        if (settings != null) {
            trim_hard_breaks_row.set_active(
                settings.get_boolean(AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS)
            );
        }
        whitespace_group.add(trim_hard_breaks_row);
        add_overrides(whitespace_group, trim_hard_breaks_row, AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS);

        var trim_code_whitespace_row = new Adw.SwitchRow();
        trim_code_whitespace_row.set_title("Trim trailing whitespace in code");
        trim_code_whitespace_row.set_subtitle("Code blocks normally preserve their contents literally.");
        if (settings != null) {
            trim_code_whitespace_row.set_active(
                settings.get_boolean(AppSettings.KEY_TRIM_WHITESPACE_IN_CODE_BLOCKS)
            );
        }
        whitespace_group.add(trim_code_whitespace_row);
        add_overrides(whitespace_group, trim_code_whitespace_row, AppSettings.KEY_TRIM_WHITESPACE_IN_CODE_BLOCKS);

        // Preserve is the escape hatch: the other two have no effect while it's on, so hide
        // them rather than leave two moot switches visible.
        var hide_while_preserving = BindingFlags.SYNC_CREATE | BindingFlags.INVERT_BOOLEAN;
        preserve_whitespace_row.bind_property("active", trim_hard_breaks_row, "visible", hide_while_preserving);
        preserve_whitespace_row.bind_property("active", trim_code_whitespace_row, "visible", hide_while_preserving);
        preserve_whitespace_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(
                    AppSettings.KEY_PRESERVE_TRAILING_WHITESPACE,
                    ((Adw.SwitchRow) row).get_active()
                );
            }
        });
        trim_hard_breaks_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(
                    AppSettings.KEY_TRIM_TWO_SPACE_HARD_BREAKS,
                    ((Adw.SwitchRow) row).get_active()
                );
            }
        });
        trim_code_whitespace_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(
                    AppSettings.KEY_TRIM_WHITESPACE_IN_CODE_BLOCKS,
                    ((Adw.SwitchRow) row).get_active()
                );
            }
        });

        page.add(whitespace_group);
        return page;
    }

    private Adw.PreferencesPage build_privacy_page() {
        var page = new_page("privacy", "Privacy", "channel-secure-symbolic");
        var recovery_group = new Adw.PreferencesGroup();
        recovery_group.set_title("Recovery");

        no_plaintext_recovery_row = new Adw.SwitchRow();
        no_plaintext_recovery_row.set_title("Don't keep copies of unsaved cards");
        no_plaintext_recovery_row.set_subtitle(
            "Emergency copies are readable files. Without them, a crash may lose recent changes."
        );
        no_plaintext_recovery_row.set_active(
            settings != null
                ? settings.get_boolean(AppSettings.KEY_NO_PLAINTEXT_RECOVERY_FILES)
                : false
        );
        no_plaintext_recovery_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(
                    AppSettings.KEY_NO_PLAINTEXT_RECOVERY_FILES,
                    ((Adw.SwitchRow) row).get_active()
                );
            }
        });
        recovery_group.add(no_plaintext_recovery_row);
        add_overrides(recovery_group, no_plaintext_recovery_row, AppSettings.KEY_NO_PLAINTEXT_RECOVERY_FILES);
        page.add(recovery_group);
        return page;
    }

    private Adw.PreferencesPage build_sync_page(Adw.PreferencesGroup[] groups) {
        var page = new_page("sync", "Sync", "view-refresh-symbolic");
        foreach (var group in groups) page.add(group);

        var sync_group = new Adw.PreferencesGroup();
        sync_group.set_title("Conflicts");
        conflict_markers_row = new Adw.SwitchRow();
        conflict_markers_row.set_title("Git conflict markers");
        conflict_markers_row.set_subtitle(
            // Rows read their subtitle as markup.
            Markup.escape_text("When combining two versions of a card, mark each clash with <<<<<<< and >>>>>>> lines instead of placing the versions one after the other.")
        );
        conflict_markers_row.set_active(
            settings != null ? settings.get_boolean(AppSettings.KEY_CONFLICT_COMBINE_MARKERS) : false
        );
        conflict_markers_row.notify["active"].connect((row, pspec) => {
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_CONFLICT_COMBINE_MARKERS, ((Adw.SwitchRow) row).get_active());
            }
        });
        sync_group.add(conflict_markers_row);
        page.add(sync_group);
        return page;
    }

    private void build_font_group(Adw.PreferencesPage page) {
        var font_group = new Adw.PreferencesGroup();
        font_group.set_title("Font");

        var stored_font = settings != null
            ? settings.get_string(AppSettings.KEY_CUSTOM_EDITOR_FONT)
            : editor_font_style.font_description;
        stored_font = EditorFontStyle.canonical_font_description(stored_font);

        custom_font_row = new Adw.SwitchRow();
        custom_font_row.set_title("Custom font");
        custom_font_row.set_active(
            settings != null
                ? settings.get_boolean(AppSettings.KEY_USE_CUSTOM_EDITOR_FONT)
                : editor_font_style.enabled
        );
        font_group.add(custom_font_row);

        custom_font_choice_row = new Adw.ActionRow();
        custom_font_choice_row.set_title(stored_font);
        custom_font_choice_row.set_activatable(true);
        custom_font_choice_row.set_visible(custom_font_row.get_active());

        var chevron = new Gtk.Image.from_icon_name("go-next-symbolic");
        chevron.set_accessible_role(Gtk.AccessibleRole.PRESENTATION);
        custom_font_choice_row.add_suffix(chevron);
        custom_font_choice_row.activated.connect(() => {
            choose_custom_font.begin();
        });
        font_group.add(custom_font_choice_row);

        editor_font_style.apply(custom_font_row.get_active(), stored_font);
        custom_font_row.notify["active"].connect(() => {
            var enabled = custom_font_row.get_active();
            custom_font_choice_row.set_visible(enabled);
            editor_font_style.apply(enabled, custom_font_choice_row.get_title());
            if (settings != null) {
                settings.set_boolean(AppSettings.KEY_USE_CUSTOM_EDITOR_FONT, enabled);
            }
        });

        page.add(font_group);
    }

    private async void choose_custom_font() {
        var initial = Pango.FontDescription.from_string(custom_font_choice_row.get_title());
        var parent = get_root() as Gtk.Window;

        try {
            var selected = yield font_picker.pick_font(parent, initial);
            if (selected != null) {
                select_custom_font(selected);
            }
        } catch (IOError.CANCELLED e) {
            // Closing the chooser leaves the current font unchanged.
        } catch (Error e) {
            warning("Unable to choose an editor font: %s", e.message);
        }
    }

    internal void select_custom_font(Pango.FontDescription description) {
        var selected = EditorFontStyle.canonical_font_description(description.to_string());
        custom_font_choice_row.set_title(selected);
        editor_font_style.apply(custom_font_row.get_active(), selected);
        if (settings != null) {
            settings.set_string(AppSettings.KEY_CUSTOM_EDITOR_FONT, selected);
        }
    }

    private void populate_style_schemes(Gtk.FlowBox flowbox) {
        var manager = GtkSource.StyleSchemeManager.get_default();
        var ids = manager.get_scheme_ids();
        if (ids == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: GtkSourceView always ships schemes; only an empty install returns null
        }

        foreach (var scheme_id in ids) {
            var scheme = manager.get_scheme(scheme_id);
            if (scheme == null) {
                continue; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: every id the manager lists resolves to a scheme
            }

            var preview = new GtkSource.StyleSchemePreview(scheme);
            preview.set_hexpand(true);
            preview.set_vexpand(false);
            preview.set_margin_top(2);
            preview.set_margin_bottom(2);
            preview.set_margin_start(2);
            preview.set_margin_end(2);
            preview.activate.connect((activated) => {
                apply_style_scheme(((!) activated.get_scheme()).get_id());
            });

            scheme_previews.set(scheme_id, preview);
            flowbox.insert(preview, -1);
        }

        sync_selected_style_scheme();
    }

    private void apply_style_scheme(string scheme_id) {
        var manager = GtkSource.StyleSchemeManager.get_default();
        var scheme = manager.get_scheme(scheme_id);
        if (scheme == null) {
            return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: only reached with the id of a preview built from a real scheme
        }
        editor_buffer.set_style_scheme(scheme);
        if (settings != null) {
            settings.set_string(AppSettings.KEY_STYLE_SCHEME_ID, scheme_id);
        }
        sync_selected_style_scheme();
    }

    private void sync_selected_style_scheme() {
        var current = editor_buffer.get_style_scheme();
        var current_id = current != null ? current.get_id() : "";

        foreach (var entry in scheme_previews.entries) {
            entry.value.set_selected(entry.key == current_id);
        }
    }

    private uint current_variant_index() {
        if (settings != null) {
            return color_scheme_to_index_value(
                AppSettings.key_to_color_scheme(settings.get_string(AppSettings.KEY_STYLE_VARIANT))
            );
        }
        return color_scheme_to_index_value(Adw.StyleManager.get_default().get_color_scheme());
    }

    internal static uint color_scheme_to_index_value(Adw.ColorScheme scheme) {
        switch (scheme) {
        case Adw.ColorScheme.FORCE_LIGHT:
            return 1;
        case Adw.ColorScheme.FORCE_DARK:
            return 2;
        default:
            return 0;
        }
    }

    internal static Adw.ColorScheme index_to_color_scheme_value(uint idx) {
        switch (idx) {
        case 1:
            return Adw.ColorScheme.FORCE_LIGHT;
        case 2:
            return Adw.ColorScheme.FORCE_DARK;
        default:
            return Adw.ColorScheme.DEFAULT;
        }
    }

    private Adw.ColorScheme index_to_color_scheme(uint idx) {
        return index_to_color_scheme_value(idx);
    }
}

}
