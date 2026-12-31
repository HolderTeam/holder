namespace HolderLinux {

// Draw directly into the visible viewport so fit and zoom work for both text and scanned pages.
internal class PdfPageView : Gtk.DrawingArea {
    public Poppler.Page? page { get; set; }
    private int highlighted_page = -1;
    private GLib.List<Poppler.Rectangle?>? highlights;

    public PdfPageView() {
        set_draw_func(draw_page);
    }

    private static void draw_page(Gtk.DrawingArea area, Cairo.Context cr, int width, int height) {
        ((PdfPageView) area).render_page(cr, width, height);
    }

    internal void set_search_match(Poppler.Document? document, SearchPdfResult? match) {
        highlights = null;
        highlighted_page = -1;
        if (document == null || match == null || match.translation_id != null || match.highlight_phrase == null ||
            match.page_number < 1 || match.page_number > document.get_n_pages()) return;
        highlighted_page = match.page_number - 1;
        var source = document.get_page(highlighted_page);
        highlights = source.find_text_with_options(
            match.highlight_phrase, Poppler.FindFlags.WHOLE_WORDS_ONLY | Poppler.FindFlags.IGNORE_DIACRITICS
        );
    }

    internal void render_page(Cairo.Context cr, int width, int height) {
        var page = this.page;
        if (page == null) return;
        double w, h;
        page.get_size(out w, out h);
        if (w <= 0 || h <= 0) return;
        var scale = double.min(width / w, height / h);
        cr.save();
        cr.translate((width - w * scale) / 2, (height - h * scale) / 2);
        cr.scale(scale, scale);
        cr.rectangle(0, 0, w, h);
        cr.clip();
        cr.set_source_rgb(1, 1, 1);
        cr.paint();
        page.render(cr);
        if (page.get_index() == highlighted_page && highlights != null) {
            // Poppler search rectangles use a bottom-left origin. The rendered page
            // uses a top-left origin and already incorporates the page rotation.
            cr.set_operator(Cairo.Operator.MULTIPLY);
            cr.set_source_rgba(1.0, 0.80, 0.12, 0.42);
            foreach (var rect in highlights) {
                cr.rectangle(rect.x1, h - rect.y2, rect.x2 - rect.x1, rect.y2 - rect.y1);
            }
            cr.fill();
        }
        cr.restore();
    }
}

// Only there to wrap: with the usual role of a cell it would say its button's name a second time.
private class PreviewActionCell : Gtk.FlowBoxChild {
    static construct {
        set_accessible_role(Gtk.AccessibleRole.GROUP);
    }

    public PreviewActionCell(Gtk.Widget button) {
        Object(child: button, focusable: false);
    }
}

public class AssetPreviewPane : Object {
    private Gtk.Label resource_label;
    private Gtk.Label filename_label;
    private Gtk.DropDown attachment_selector;
    private Gtk.StringList attachment_names;
    private Gtk.Stack state_stack;
    private Gtk.Picture picture;
    private Gtk.ScrolledWindow picture_scroller;
    private Gtk.Label document_title;
    private string original_pdf_title = "";
    private Gtk.Label document_details;
    private Gtk.Label error_label;
    private Gtk.Label zoom_label;
    private Gtk.Button previous_button;
    private Gtk.Button next_button;
    private Gtk.Button open_external_button;
    private Gtk.Button export_button;
    private Gtk.Button linked_cards_button;
    private ProjectResource? preview_resource;
    private Gdk.Texture? texture;
    private PdfPageView pdf_view;
    private Poppler.Document? pdf;
    private int page_index;
    private Gtk.ToggleButton text_button;
    private Gtk.TextView saved_text_view;
    private Gtk.TextTag saved_text_highlight;
    private SearchPdfResult? saved_text_match;
    private PdfTranslation? matched_translation;
    private SearchPdfResult? highlighted_text_match;
    private Gtk.ScrolledWindow saved_text_scroll;
    private Gtk.Label saved_text_status;
    private Gtk.Button copy_page_button;
    private Gtk.Button current_text_button;
    private Gtk.Button review_ocr_button;
    private Gtk.Box ocr_review_controls;
    private Gtk.DropDown ocr_language;
    private Gtk.StringList ocr_language_names;
    private Gtk.Button preview_ocr_button;
    private Gtk.Button save_ocr_button;
    private Gtk.Button cancel_ocr_button;
    private Gtk.Label ocr_status;
    private PdfOcrPreview? ocr_preview;
    private bool ocr_supported;
    private Gtk.Button translate_button;
    private Gtk.Button read_translation_button;
    private Gtk.MenuButton saved_translations_menu;
    private Gtk.Box saved_translation_choices;
    private int saved_translation_count;
    private Gtk.Box translation_controls;
    private Gtk.Label translation_status;
    private Gtk.DropDown translation_language;
    private Gee.ArrayList<LanguagePackState> source_languages = new Gee.ArrayList<LanguagePackState>();
    private Gtk.Button preview_translation_button;
    private Gtk.Button save_translation_button;
    private Gtk.Button translation_languages_button;
    private Gtk.Box automatic_translation_notice;
    private Gtk.Label automatic_translation_status;
    private Gtk.Button automatic_translation_languages;
    private string? automatic_translation_pack_source;
    private Gtk.Button close_translation_button;
    private PdfTranslation? translation;
    private bool translation_source_available;
    private bool saved_translation_available;
    private Gtk.Widget page_navigation;
    private Gtk.Box zoom_controls;
    private string[] saved_pages = {};
    private bool loading_saved_text;
    private string pdf_visual_state = "loading";
    private Gtk.Label page_label;
    private Gtk.Button previous_page;
    private Gtk.Button next_page;
    private double zoom = 0.0;
    private bool changing_selection = false;
    private Gee.ArrayList<CardAttachment> attachments = new Gee.ArrayList<CardAttachment>();

    public Gtk.Widget widget { get; private set; }
    public signal void saved_text_requested(bool use_current_extraction);
    internal signal void ocr_review_opened();
    internal signal void ocr_review_closed();
    internal signal void ocr_preview_requested(string language);
    internal signal void ocr_save_requested(PdfOcrPreview preview);
    internal uint ocr_review_generation { get; private set; }
    internal uint translation_generation { get; private set; }
    internal signal void translate_requested(string source_language);
    internal signal void saved_translation_requested(SavedPdfTranslation? choice);
    internal signal void translation_save_requested(PdfTranslation preview);
    internal signal void translation_catalog_requested();
    internal signal void translation_languages_requested(string? language);
    public signal void attach_requested();
    public signal void close_requested();
    public signal void attachment_selected(uint index);
    public signal void open_external_requested();
    public signal void export_requested();
    public signal void linked_cards_requested(ProjectResource resource);

    public AssetPreviewPane() {
        widget = build_ui();
        show_empty();
    }

    public void set_attachments(Gee.ArrayList<CardAttachment> values, int selected_index = 0,
                                bool preserve_preview = false) {
        attachments = values;
        // The dropdown selects the first item as soon as one is appended, which would announce a
        // selection nobody made; keep the guard up for the whole rebuild.
        changing_selection = true;
        attachment_names.splice(0, attachment_names.get_n_items(), {});
        foreach (var attachment in attachments) {
            attachment_names.append(attachment.title ?? attachment.asset.original_filename);
        }
        var has_many = attachments.size > 1;
        attachment_selector.set_visible(has_many);
        previous_button.set_visible(has_many);
        next_button.set_visible(has_many);
        if (attachments.size == 0) {
            changing_selection = false;
            show_empty();
            return;
        }
        var index = selected_index.clamp(0, attachments.size - 1);
        attachment_selector.set_selected((uint) index);
        changing_selection = false;
        if (preserve_preview) {
            set_header(attachments[index]);
        } else {
            show_loading(attachments[index]);
        }
        refresh_navigation_buttons(index);
    }

    public void select_attachment(int index) {
        if (index < 0 || index >= attachments.size) {
            return;
        }
        changing_selection = true;
        attachment_selector.set_selected((uint) index);
        changing_selection = false;
        attachment_selected((uint) index);
        refresh_navigation_buttons(index);
    }

    public void show_loading(CardAttachment attachment) {
        reset_saved_text();
        clear_pdf();
        set_header(attachment);
        open_external_button.set_sensitive(false);
        export_button.set_sensitive(false);
        state_stack.set_visible_child_name("loading");
    }

    public void show_image(CardAttachment attachment, string cached_path) throws Error {
        reset_saved_text();
        clear_pdf();
        set_header(attachment);
        texture = Gdk.Texture.from_filename(cached_path);
        picture.set_paintable(texture);
        picture.set_alternative_text(attachment.resource.desc ?? attachment.resource.label);
        set_fit();
        open_external_button.set_sensitive(true);
        export_button.set_sensitive(true);
        state_stack.set_visible_child_name("image");
    }

    public void enable_saved_pdf_text(int page_number, bool can_review_ocr = false) {
        page_index = page_number - 1;
        ocr_supported = can_review_ocr;
        text_button.set_visible(true);
    }

    internal void open_saved_pdf_text() {
        text_button.set_active(true);
    }

    internal void load_pdf_text_for_translation() {
        if (text_button.get_visible() && saved_pages.length == 0 && !loading_saved_text &&
            !ocr_review_controls.get_visible() && !translation_controls.get_visible()) {
            request_saved_text(false);
        }
    }

    public void show_pdf(CardAttachment attachment, string cached_path, int page_number = 1,
                         SearchPdfResult? match = null) {
        set_header(attachment);
        texture = null;
        picture.set_paintable(null);
        try {
            pdf = new Poppler.Document.from_gfile(File.new_for_path(cached_path), null);
            if (pdf.get_n_pages() == 0) throw new IOError.INVALID_DATA("The PDF has no pages.");
            if (page_number < 1 || page_number > pdf.get_n_pages()) {
                throw new IOError.INVALID_DATA("The requested page is no longer in this PDF.");
            }
            if (!text_button.get_visible()) page_index = page_number - 1;
            pdf_view.set_search_match(pdf, match);
            set_fit();
            pdf_visual_state = "pdf";
            update_pdf_view();
        } catch (Error e) {
            show_error(attachment, "Could not preview this PDF: " + e.message);
        }
        // The verified original can still be opened or exported if decoding fails.
        open_external_button.set_sensitive(true);
        export_button.set_sensitive(true);
    }

    public void show_saved_pdf_text(string[] pages, string? match_unavailable = null, SearchPdfResult? match = null) {
        saved_text_match = match;
        matched_translation = null;
        loading_saved_text = false;
        saved_pages = pages;
        current_text_button.set_visible(match_unavailable != null);
        review_ocr_button.set_visible(ocr_supported && match_unavailable == null);
        saved_text_status.set_text(match_unavailable ?? "No saved text is available for this PDF yet.");
        update_pdf_view();
    }

    public void show_saved_pdf_text_error(string message) {
        loading_saved_text = false;
        saved_text_status.set_text("Could not load saved PDF text. " + message);
        update_pdf_view();
    }

    internal void show_pdf_extraction_pending() {
        review_ocr_button.set_visible(ocr_supported);
        saved_text_status.set_text("No saved text is available for this PDF yet.");
    }

    private void on_text_toggled() {
        if (!text_button.get_visible()) return;
        if (text_button.get_active() && saved_pages.length == 0 && translation == null && !loading_saved_text &&
            !ocr_review_controls.get_visible()) {
            request_saved_text(false);
        } else {
            update_pdf_view();
        }
    }

    private void request_saved_text(bool use_current_extraction) {
        loading_saved_text = true;
        current_text_button.set_visible(false);
        review_ocr_button.set_visible(false);
        set_translation_source(false);
        saved_text_status.set_text("Loading saved text…");
        update_pdf_view();
        saved_text_requested(use_current_extraction);
    }

    private void move_pdf_page(int delta) {
        page_index += delta;
        update_pdf_view();
    }

    private void update_pdf_view() {
        var show_text = text_button.get_active();
        unowned string[] pages = saved_pages;
        if (translation != null) pages = translation.pages;
        else if (ocr_preview != null) pages = ocr_preview.result.pages;
        var show_translation_actions = !translation_controls.get_visible() && !ocr_review_controls.get_visible();
        translate_button.set_visible(show_translation_actions && translation_source_available);
        read_translation_button.set_visible(show_translation_actions && saved_translation_available);
        saved_translations_menu.set_visible(show_translation_actions && saved_translation_count > 1);
        review_ocr_button.set_sensitive(!translation_controls.get_visible() && !ocr_review_controls.get_visible());
        zoom_controls.set_visible(!show_text);
        var page_count = show_text && pages.length > 0 ? pages.length : (pdf?.get_n_pages() ?? 0);
        if (page_count > 0) {
            page_index = page_index.clamp(0, page_count - 1);
            page_label.set_text("Page %d of %d".printf(page_index + 1, page_count));
        }
        page_navigation.set_visible(page_count > 0);
        previous_page.set_sensitive(page_index > 0);
        next_page.set_sensitive(page_index + 1 < page_count);
        if (show_text) {
            var has_saved_page = page_index >= 0 && page_index < pages.length;
            var text = has_saved_page ? pages[page_index] : "";
            var changed_text = saved_text_view.buffer.text != text;
            if (changed_text) {
                saved_text_view.buffer.set_text(text);
                saved_text_scroll.get_vadjustment().set_value(0);
            }
            saved_text_scroll.set_visible(has_saved_page && text.length > 0);
            if (has_saved_page && text.length == 0) {
                saved_text_status.set_text(translation != null ? "No translated text on this page."
                    : ocr_preview == null ? "No text was saved for this page." : "No text was recognized on this page.");
            }
            saved_text_status.set_visible(!saved_text_scroll.get_visible());
            copy_page_button.set_sensitive(saved_text_scroll.get_visible());
            state_stack.set_visible_child_name("pdf-text");
            var match = saved_text_match;
            if (match == null || match.page_match_ranges.length == 0 || match.page_number != page_index + 1 ||
                translation != matched_translation || ocr_preview != null) match = null;
            if (changed_text || highlighted_text_match != match) {
                highlighted_text_match = match;
                highlight_saved_text(text, match);
            }
        } else {
            if (pdf != null) {
                pdf_view.page = pdf.get_page(page_index);
                if (zoom > 0) set_zoom(zoom);
                pdf_view.queue_draw();
            }
            state_stack.set_visible_child_name(pdf_visual_state);
        }
    }

    private void highlight_saved_text(string text, SearchPdfResult? match) {
        var buffer = saved_text_view.buffer;
        Gtk.TextIter start, end;
        buffer.get_bounds(out start, out end);
        buffer.remove_tag(saved_text_highlight, start, end);
        if (match == null) return;
        foreach (var range in match.page_match_ranges) {
            if (!range.fits_utf8(text)) return;
        }

        int previous_byte = 0;
        int previous_char = 0;
        foreach (var range in match.page_match_ranges) {
            // Core supplies byte offsets. GtkTextBuffer uses character offsets.
            var first_char = previous_char +
                text.substring(previous_byte, range.start_byte - previous_byte).char_count();
            var last_char = first_char +
                text.substring(range.start_byte, range.end_byte - range.start_byte).char_count();
            buffer.get_iter_at_offset(out start, first_char);
            buffer.get_iter_at_offset(out end, last_char);
            buffer.apply_tag(saved_text_highlight, start, end);
            if (previous_byte == 0) {
                var mark = buffer.get_mark("pdf-search-match");
                buffer.move_mark(mark, start);
                saved_text_view.scroll_to_mark(mark, 0.03, true, 0.0, 0.3);
            }
            previous_byte = range.end_byte;
            previous_char = last_char;
        }
    }

    private void reset_saved_text() {
        saved_text_match = null;
        matched_translation = null;
        highlighted_text_match = null;
        reset_ocr_review();
        set_translation_source(false);
        ocr_supported = false;
        review_ocr_button.set_visible(false);
        text_button.set_visible(false);
        text_button.set_active(false);
        page_navigation.set_visible(false);
        zoom_controls.set_visible(true);
        page_index = 0;
        pdf_visual_state = "loading";
        saved_pages = {};
        current_text_button.set_visible(false);
        loading_saved_text = false;
        saved_text_view.buffer.set_text("");
    }

    internal void set_translation_source(bool available) {
        translation_source_available = available;
        saved_translation_available = false;
        saved_translation_count = 0;
        saved_translations_menu.set_visible(false);
        close_translation();
        translate_button.set_visible(available);
        read_translation_button.set_visible(false);
        show_automatic_translation_needs(null);
    }

    internal void show_automatic_translation_needs(AutomaticPdfTranslationNeeds? needs) {
        var messages = new Gee.ArrayList<string>();
        var missing = needs?.missing_packs ?? new string[0];
        if (missing.length > 0)
            messages.add("Automatic translation needs %s.".printf(string.joinv(", ", missing)));
        var unsupported = needs?.unsupported_languages ?? new string[0];
        if (unsupported.length > 0)
            messages.add("No translation pack for %s into the Primary language.".printf(
                string.joinv(", ", unsupported)));
        automatic_translation_pack_source = null;
        if (missing.length > 0) {
            var separator = missing[0].last_index_of("-");
            if (separator > 0) automatic_translation_pack_source = missing[0].substring(0, separator);
        }
        automatic_translation_status.set_text(string.joinv("\n", messages.to_array()));
        automatic_translation_languages.set_visible(missing.length > 0);
        automatic_translation_notice.set_visible(!messages.is_empty);
    }

    private string describe_saved_translation(SavedPdfTranslation result) {
        var description = result.label?.strip();
        if (description == null || description == "") description = "Saved translation";
        if (result.automatic != null) description += result.automatic == true ? " · Automatic" : " · Reviewed";
        if (result.source_is_current == null) return description + " · Source revision unavailable";
        if (result.source_is_current == false) return description + " · Earlier source revision";
        return description;
    }

    internal void offer_saved_pdf_translations(Gee.ArrayList<SavedPdfTranslation> results) {
        saved_translation_available = results.size > 0;
        saved_translation_count = results.size;
        var language = results.is_empty ? null : translation_language_name(results[0].target_language);
        read_translation_button.set_label(language == null ? "Translation" : "%s Translation".printf(language));
        while (saved_translation_choices.get_first_child() != null) {
            saved_translation_choices.remove(saved_translation_choices.get_first_child());
        }
        foreach (var result in results) {
            var label = describe_saved_translation(result);
            if (result.created_at != null) {
                var date = new DateTime.from_unix_local(result.created_at);
                if (date != null) label += " · " + date.format("%x %X");
            }
            var choice = new Gtk.Button.with_label(label);
            choice.set_tooltip_text(label);
            var choice_label = (Gtk.Label) choice.get_child();
            choice_label.set_ellipsize(Pango.EllipsizeMode.MIDDLE);
            choice_label.set_max_width_chars(64);
            choice.add_css_class("flat");
            choice.clicked.connect(() => {
                saved_translations_menu.popdown();
                open_saved_translation(result);
            });
            saved_translation_choices.append(choice);
        }
        update_pdf_view();
    }

    private void open_saved_translation(SavedPdfTranslation? choice) {
        translation_controls.set_visible(true);
        set_translation_progress("Loading saved translation…");
        text_button.set_active(true);
        update_pdf_view();
        saved_translation_requested(choice);
    }

    internal void close_translation() {
        if (!translation_controls.get_visible()) return;
        translation_generation++;
        if (matched_translation != null) {
            matched_translation = null;
            saved_text_match = null;
        }
        translation = null;
        resource_label.set_text(original_pdf_title);
        translation_controls.set_visible(false);
        update_pdf_view();
    }

    internal void set_translation_progress(string message, bool saving = false) {
        translation_status.set_text(message);
        translation_status.set_wrap(true);
        translation_status.set_ellipsize(Pango.EllipsizeMode.NONE);
        translation_status.set_tooltip_text(null);
        translation_language.set_visible(false);
        preview_translation_button.set_visible(false);
        save_translation_button.set_visible(false);
        translation_languages_button.set_visible(false);
        close_translation_button.set_sensitive(!saving);
    }

    internal void show_translation_result(PdfTranslation result, SavedPdfTranslation? choice = null) {
        translation = result;
        var title = result.payload.get_member("title");
        var original = result.payload.get_member("current_source_title");
        if (original != null && original.get_value_type() == typeof(string))
            original_pdf_title = original.get_string();
        resource_label.set_text(title != null && title.get_value_type() == typeof(string)
            ? title.get_string() : original_pdf_title);
        if (choice != null) {
            set_translation_progress(describe_saved_translation(choice));
        } else {
            var code = result.payload.get_string_member_with_default("target_language", "en");
            var target = translation_language_name(code) ?? code;
            set_translation_progress(result.resource_id == null
                ? "Unsaved %s translation".printf(target)
                : "Saved %s translation".printf(target));
        }
        var pages = result.payload.get_member("pages");
        if (pages != null && pages.get_node_type() == Json.NodeType.ARRAY) {
            var unclassified = new Gee.ArrayList<string>();
            foreach (unowned var node in pages.get_array().get_elements()) {
                if (node.get_node_type() != Json.NodeType.OBJECT) continue;
                var page = node.get_object();
                if (page.get_boolean_member_with_default("language_unclassified", false))
                    unclassified.add(page.get_int_member("source_page_number").to_string());
            }
            if (unclassified.size > 0) {
                var numbers = string.joinv(", ", unclassified.to_array());
                var notice = unclassified.size == 1 ? "Review unchanged page %s".printf(numbers)
                                                    : "Review unchanged pages %s".printf(numbers);
                var status = "%s · %s".printf(translation_status.get_text(), notice);
                translation_status.set_wrap(false);
                translation_status.set_ellipsize(Pango.EllipsizeMode.END);
                translation_status.set_text(status);
                translation_status.set_tooltip_text("%s. Language detection was inconclusive.".printf(status));
            }
        }
        save_translation_button.set_visible(result.resource_id == null);
        if (result.resource_id != null) saved_translation_available = true;
        update_pdf_view();
    }

    internal void show_matched_translation(PdfTranslation result, SearchPdfResult match) {
        saved_text_match = match;
        matched_translation = result;
        loading_saved_text = false;
        translation_controls.set_visible(true);
        show_translation_result(result);
    }

    internal void show_translation_error(string message, bool retry, bool offer_languages) {
        set_translation_progress(message);
        translation_language.set_visible(retry);
        preview_translation_button.set_visible(retry);
        translation_languages_button.set_visible(offer_languages);
        save_translation_button.set_visible(translation != null && translation.resource_id == null);
    }

    internal void show_translation_languages(Gee.ArrayList<LanguagePackState> catalog) {
        source_languages.clear();
        foreach (var pack in catalog) {
            if (pack.target_language == "en") source_languages.add(pack);
        }
        source_languages.sort((a, b) => {
            if ((a.status == "installed") != (b.status == "installed")) return a.status == "installed" ? -1 : 1;
            return a.source_name.collate(b.source_name);
        });
        if (source_languages.is_empty) {
            show_translation_error("Translation is unavailable on this daemon.", false, false);
            return;
        }
        var names = new Gtk.StringList({"Select Language"});
        foreach (var pack in source_languages) names.append(pack.source_name);
        translation_language.set_model(names);
        translation_language.set_selected(0);
        set_translation_progress("Choose a source language.");
        translation_language.set_visible(true);
        preview_translation_button.set_sensitive(false);
        preview_translation_button.set_visible(true);
    }

    internal void update_translation_languages(Gee.Map<string, LanguagePackState> packs) {
        // Keep the picker order and current selection stable as downloads finish.
        var selected = selected_translation_language();
        for (int i = 0; i < source_languages.size; i++) {
            var previous = source_languages[i];
            var current = packs[previous.source_language];
            if (current == null || current.id != previous.id) continue;
            source_languages[i] = current;
            if (previous == selected && translation_controls.visible && translation_language.visible &&
                (previous.status != current.status || previous.failure != current.failure)) {
                render_translation_language();
            }
        }
    }

    private void render_translation_language() {
        var pack = selected_translation_language();
        translation_languages_button.set_visible(pack != null && pack.status != "installed");
        preview_translation_button.set_sensitive(pack != null);
        if (pack == null) {
            translation_status.set_text("Choose a source language.");
        } else if (pack.status == "installed") {
            translation_status.set_text("%s is ready to translate.".printf(pack.source_name));
        } else if (pack.status == "installing") {
            translation_status.set_text("Downloading %s…".printf(pack.source_name));
        } else {
            translation_status.set_text(pack.failure ?? "Add %s to translate this document.".printf(pack.source_name));
        }
    }

    private LanguagePackState? selected_translation_language() {
        var index = translation_language.get_selected();
        return index > 0 && index <= source_languages.size ? source_languages[(int) index - 1] : null;
    }

    private static string? translation_language_name(string? code) {
        if (code == "en") return "English";
        if (code == "fr") return "French";
        return null;
    }

    private void build_translation(Gtk.Box text_box) {
        translate_button = new Gtk.Button.with_label("Translate to English") { halign = Gtk.Align.CENTER };
        read_translation_button = new Gtk.Button.with_label("Translation");
        text_box.append(translate_button);
        saved_translations_menu = new Gtk.MenuButton() { label = "Saved Translations", halign = Gtk.Align.CENTER };
        saved_translation_choices = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
        var choices_scroll = new Gtk.ScrolledWindow() {
            propagate_natural_height = true, propagate_natural_width = true, max_content_height = 300
        };
        choices_scroll.set_child(saved_translation_choices);
        var choices = new Gtk.Popover();
        choices.set_child(choices_scroll);
        saved_translations_menu.set_popover(choices);
        text_box.append(saved_translations_menu);
        automatic_translation_notice = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8) {
            visible = false, margin_start = 12, margin_end = 12
        };
        automatic_translation_status = new Gtk.Label("") { xalign = 0, hexpand = true, wrap = true };
        automatic_translation_languages = new Gtk.Button.with_label("Install translation packs");
        automatic_translation_languages.clicked.connect(() => {
            translation_languages_requested(automatic_translation_pack_source);
        });
        automatic_translation_notice.append(automatic_translation_status);
        automatic_translation_notice.append(automatic_translation_languages);
        text_box.append(automatic_translation_notice);

        translation_controls = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) {
            visible = false, margin_start = 12, margin_end = 12
        };
        translation_status = new Gtk.Label("") { wrap = true, xalign = 0 };
        translation_language = new Gtk.DropDown(null, new Gtk.PropertyExpression(typeof(Gtk.StringObject), null, "string")) {
            enable_search = true
        };
        translation_language.set_tooltip_text("Source language");
        preview_translation_button = new Gtk.Button.with_label("Preview Translation") { sensitive = false };
        translation_languages_button = new Gtk.Button.with_label("Add languages");
        save_translation_button = new Gtk.Button.with_label("Save Translation");
        save_translation_button.add_css_class("suggested-action");
        close_translation_button = new Gtk.Button.with_label("Back to PDF Text");
        translation_controls.append(translation_status);
        translation_controls.append(translation_language);
        translation_controls.append(preview_translation_button);
        translation_controls.append(translation_languages_button);
        translation_controls.append(save_translation_button);
        translation_controls.append(close_translation_button);
        text_box.append(translation_controls);

        translate_button.clicked.connect(() => {
            translation_controls.set_visible(true);
            set_translation_progress("Checking languages…");
            update_pdf_view();
            translation_catalog_requested();
        });
        translation_language.notify["selected"].connect(render_translation_language);
        preview_translation_button.clicked.connect(() => {
            var pack = selected_translation_language();
            if (pack == null) return;
            set_translation_progress("Starting translation…");
            translate_requested(pack.source_language);
        });
        read_translation_button.clicked.connect(() => open_saved_translation(null));
        save_translation_button.clicked.connect(() => {
            if (translation == null || translation.resource_id != null) return;
            set_translation_progress("Saving translation…", true);
            translation_save_requested(translation);
        });
        close_translation_button.clicked.connect(() => {
            close_translation();
            if (text_button.get_active() && saved_pages.length == 0) request_saved_text(true);
        });
        translation_languages_button.clicked.connect(() => {
            translation_languages_requested(selected_translation_language()?.source_language);
        });
    }

    public void offer_german_ocr() {
        ocr_language_names.append("German");
    }

    public void show_ocr_review_result(PdfOcrPreview preview) {
        ocr_preview = preview;
        ocr_status.set_text(preview.planning_explanation ?? "Unsaved OCR preview");
        save_ocr_button.set_label(preview.replaces_saved ? "Replace Saved Text" : "Save Extracted Text");
        save_ocr_button.set_visible(true);
        save_ocr_button.set_sensitive(true);
        update_pdf_view();
    }

    public void show_ocr_review_error(string message) {
        ocr_status.set_text(message);
        preview_ocr_button.set_sensitive(ocr_preview == null);
        ocr_language.set_sensitive(ocr_preview == null);
        save_ocr_button.set_sensitive(ocr_preview != null);
        cancel_ocr_button.set_sensitive(true);
    }

    public void finish_ocr_review(PdfExtractionText saved) {
        reset_ocr_review();
        show_saved_pdf_text(saved.pages);
    }

    public void close_ocr_review() {
        if (!ocr_review_controls.get_visible()) return;
        reset_ocr_review();
        if (loading_saved_text) update_pdf_view();
        else show_saved_pdf_text(saved_pages);
    }

    private void reset_ocr_review() {
        var was_open = ocr_review_controls.get_visible();
        ocr_review_generation++;
        ocr_preview = null;
        ocr_review_controls.set_visible(false);
        review_ocr_button.set_sensitive(true);
        if (was_open) ocr_review_closed();
    }

    private void build_ocr_review(Gtk.Box text_box) {
        review_ocr_button = new Gtk.Button.with_label("Review OCR…") { halign = Gtk.Align.CENTER };
        text_box.append(review_ocr_button);

        ocr_review_controls = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) { margin_start = 12, margin_end = 12 };
        ocr_language_names = new Gtk.StringList(null);
        ocr_language = new Gtk.DropDown(ocr_language_names, null);
        ocr_language.set_tooltip_text("OCR language");
        preview_ocr_button = new Gtk.Button.with_label("Preview OCR");
        save_ocr_button = new Gtk.Button.with_label("Save Extracted Text");
        save_ocr_button.add_css_class("suggested-action");
        cancel_ocr_button = new Gtk.Button.with_label("Cancel Review");
        ocr_status = new Gtk.Label("") { wrap = true, xalign = 0 };
        ocr_review_controls.append(ocr_language);
        ocr_review_controls.append(preview_ocr_button);
        ocr_review_controls.append(ocr_status);
        ocr_review_controls.append(save_ocr_button);
        ocr_review_controls.append(cancel_ocr_button);
        text_box.append(ocr_review_controls);

        review_ocr_button.clicked.connect(() => {
            review_ocr_button.set_sensitive(false);
            ocr_language_names.splice(0, ocr_language_names.get_n_items(), {"English", "French", "Automatic"});
            ocr_language.set_selected(0);
            ocr_language.set_sensitive(true);
            preview_ocr_button.set_sensitive(true);
            save_ocr_button.set_visible(false);
            cancel_ocr_button.set_sensitive(true);
            ocr_status.set_text("OCR applies to pages without embedded text.");
            ocr_review_controls.set_visible(true);
            update_pdf_view();
            ocr_review_opened();
        });
        preview_ocr_button.clicked.connect(() => {
            ocr_status.set_text("Preparing OCR preview…");
            preview_ocr_button.set_sensitive(false);
            ocr_language.set_sensitive(false);
            var selected = ocr_language_names.get_string(ocr_language.get_selected());
            switch (selected) {
                case "French": ocr_preview_requested("fra"); break;
                case "German": ocr_preview_requested("deu"); break;
                case "Automatic": ocr_preview_requested("auto"); break;
                default: ocr_preview_requested("eng"); break;
            }
        });
        save_ocr_button.clicked.connect(() => {
            if (ocr_preview == null) return;
            ocr_status.set_text("Saving reviewed text…");
            save_ocr_button.set_sensitive(false);
            cancel_ocr_button.set_sensitive(false);
            ocr_save_requested(ocr_preview);
        });
        cancel_ocr_button.clicked.connect(close_ocr_review);
    }

    private void clear_pdf() {
        pdf_view.page = null;
        pdf_view.set_search_match(null, null);
        pdf = null;
    }

    public void show_document(CardAttachment attachment) {
        reset_saved_text();
        clear_pdf();
        set_header(attachment);
        texture = null;
        picture.set_paintable(null);
        document_title.set_text(attachment.asset.original_filename);
        document_details.set_text("%s · %s".printf(
            attachment.asset.media_type,
            format_byte_size(attachment.asset.byte_size)
        ));
        open_external_button.set_sensitive(true);
        export_button.set_sensitive(true);
        state_stack.set_visible_child_name("document");
    }

    public void show_error(CardAttachment? attachment, string message) {
        clear_pdf();
        if (attachment != null) {
            set_header(attachment);
        } else {
            preview_resource = null;
            linked_cards_button.set_visible(false);
        }
        error_label.set_text(message);
        open_external_button.set_sensitive(false);
        export_button.set_sensitive(false);
        if (attachment != null && text_button.get_visible() && attachment.asset.media_type == "application/pdf") {
            pdf_visual_state = "error";
            update_pdf_view();
        } else {
            reset_saved_text();
            state_stack.set_visible_child_name("error");
        }
    }

    public void show_empty() {
        reset_saved_text();
        clear_pdf();
        texture = null;
        picture.set_paintable(null);
        resource_label.set_text("Asset Preview");
        filename_label.set_text("No attachment selected");
        preview_resource = null;
        linked_cards_button.set_visible(false);
        open_external_button.set_sensitive(false);
        export_button.set_sensitive(false);
        state_stack.set_visible_child_name("empty");
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        root.set_size_request(280, -1);
        root.add_css_class("view");

        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        header.set_margin_top(8);
        header.set_margin_bottom(8);
        header.set_margin_start(10);
        header.set_margin_end(6);
        var titles = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
        titles.set_hexpand(true);
        resource_label = new Gtk.Label("Asset Preview") { xalign = 0.0f };
        resource_label.add_css_class("heading");
        resource_label.set_ellipsize(Pango.EllipsizeMode.END);
        filename_label = new Gtk.Label("No attachment selected") { xalign = 0.0f };
        filename_label.add_css_class("dim-label");
        filename_label.set_ellipsize(Pango.EllipsizeMode.END);
        titles.append(resource_label);
        titles.append(filename_label);
        header.append(titles);
        linked_cards_button = new Gtk.Button.from_icon_name("view-list-symbolic");
        linked_cards_button.set_tooltip_text("Show linked cards");
        linked_cards_button.clicked.connect(() => {
            if (preview_resource != null) {
                linked_cards_requested(preview_resource);
            }
        });
        header.append(linked_cards_button);
        var close_button = new Gtk.Button.from_icon_name("window-close-symbolic");
        close_button.set_tooltip_text("Close Asset Preview");
        close_button.add_css_class("flat");
        close_button.clicked.connect(() => { close_requested(); });
        header.append(close_button);
        root.append(header);
        root.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));

        attachment_names = new Gtk.StringList(null);
        attachment_selector = new Gtk.DropDown(attachment_names, null);
        attachment_selector.set_margin_top(8);
        attachment_selector.set_margin_start(10);
        attachment_selector.set_margin_end(10);
        attachment_selector.set_tooltip_text("Choose an attachment on this Card");
        attachment_selector.notify["selected"].connect(() => {
            if (!changing_selection && attachment_selector.get_selected() != Gtk.INVALID_LIST_POSITION) {
                attachment_selected(attachment_selector.get_selected());
                refresh_navigation_buttons((int) attachment_selector.get_selected());
            }
        });
        root.append(attachment_selector);

        state_stack = new Gtk.Stack();
        state_stack.set_vexpand(true);
        state_stack.set_hexpand(true);
        state_stack.add_named(centered_label("No attachments on this Card."), "empty");
        var spinner = new Gtk.Spinner();
        spinner.start();
        spinner.set_halign(Gtk.Align.CENTER);
        spinner.set_valign(Gtk.Align.CENTER);
        state_stack.add_named(spinner, "loading");

        picture = new Gtk.Picture();
        picture.set_content_fit(Gtk.ContentFit.CONTAIN);
        picture.set_can_shrink(true);
        picture.set_halign(Gtk.Align.CENTER);
        picture.set_valign(Gtk.Align.CENTER);
        picture_scroller = new Gtk.ScrolledWindow();
        picture_scroller.set_child(picture);
        picture_scroller.set_vexpand(true);
        picture_scroller.set_hexpand(true);
        state_stack.add_named(picture_scroller, "image");

        pdf_view = new PdfPageView();
        var pdf_scroll = new Gtk.ScrolledWindow();
        pdf_scroll.set_child(pdf_view);
        pdf_scroll.set_vexpand(true);
        state_stack.add_named(pdf_scroll, "pdf");

        var text_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        saved_text_status = centered_label("") as Gtk.Label;
        saved_text_status.set_wrap(true);
        saved_text_status.set_vexpand(true);
        saved_text_view = new Gtk.TextView() {
            editable = false, wrap_mode = Gtk.WrapMode.WORD_CHAR,
            left_margin = 12, right_margin = 12, top_margin = 8, bottom_margin = 8
        };
        saved_text_highlight = new Gtk.TextTag("pdf-search-match") {
            background = "#f5d76e", foreground = "#242014"
        };
        saved_text_view.buffer.get_tag_table().add(saved_text_highlight);
        Gtk.TextIter text_start;
        saved_text_view.buffer.get_start_iter(out text_start);
        saved_text_view.buffer.create_mark("pdf-search-match", text_start, true);
        saved_text_scroll = new Gtk.ScrolledWindow();
        saved_text_scroll.set_child(saved_text_view);
        saved_text_scroll.set_vexpand(true);
        text_box.append(saved_text_scroll);
        text_box.append(saved_text_status);
        copy_page_button = new Gtk.Button.with_label("Copy Page Text");
        copy_page_button.set_halign(Gtk.Align.CENTER);
        copy_page_button.clicked.connect(() => {
            copy_page_button.get_clipboard().set_text(saved_text_view.buffer.text);
        });
        text_box.append(copy_page_button);
        current_text_button = new Gtk.Button.with_label("Show Current Text");
        current_text_button.set_halign(Gtk.Align.CENTER);
        current_text_button.clicked.connect(() => request_saved_text(true));
        text_box.append(current_text_button);
        build_ocr_review(text_box);
        build_translation(text_box);
        state_stack.add_named(text_box, "pdf-text");

        text_button = new Gtk.ToggleButton.with_label("Text");
        text_button.set_tooltip_text("Show saved PDF text");
        text_button.toggled.connect(on_text_toggled);
        var pdf_view_controls = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) { halign = Gtk.Align.CENTER };
        pdf_view_controls.append(text_button);
        pdf_view_controls.append(read_translation_button);
        root.append(pdf_view_controls);

        var pages = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        pages.set_halign(Gtk.Align.CENTER);
        previous_page = icon_button("go-previous-symbolic", "Previous page");
        previous_page.clicked.connect(() => move_pdf_page(-1));
        next_page = icon_button("go-next-symbolic", "Next page");
        next_page.clicked.connect(() => move_pdf_page(1));
        page_label = new Gtk.Label("");
        pages.append(previous_page);
        pages.append(page_label);
        pages.append(next_page);
        page_navigation = pages;

        var document_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        document_box.set_halign(Gtk.Align.CENTER);
        document_box.set_valign(Gtk.Align.CENTER);
        var document_icon = new Gtk.Image.from_icon_name("x-office-document-symbolic");
        document_icon.set_pixel_size(64);
        document_box.append(document_icon);
        document_title = new Gtk.Label("");
        document_title.set_wrap(true);
        document_title.set_justify(Gtk.Justification.CENTER);
        document_box.append(document_title);
        document_details = new Gtk.Label("");
        document_details.add_css_class("dim-label");
        document_box.append(document_details);
        state_stack.add_named(document_box, "document");

        error_label = centered_label("") as Gtk.Label;
        error_label.set_wrap(true);
        error_label.add_css_class("error");
        state_stack.add_named(error_label, "error");
        root.append(state_stack);
        root.append(page_navigation);

        var controls = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
        controls.set_margin_top(6);
        controls.set_margin_bottom(8);
        controls.set_margin_start(8);
        controls.set_margin_end(8);
        previous_button = icon_button("go-previous-symbolic", "Previous attachment");
        previous_button.clicked.connect(() => {
            select_attachment((int) attachment_selector.get_selected() - 1);
        });
        controls.append(previous_button);
        next_button = icon_button("go-next-symbolic", "Next attachment");
        next_button.clicked.connect(() => {
            select_attachment((int) attachment_selector.get_selected() + 1);
        });
        controls.append(next_button);
        zoom_controls = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
        var fit_button = new Gtk.Button.with_label("Fit");
        fit_button.set_tooltip_text("Fit to preview");
        fit_button.clicked.connect(() => { set_fit(); });
        zoom_controls.append(fit_button);
        var actual_button = new Gtk.Button.with_label("100%");
        actual_button.set_tooltip_text("Show at actual size");
        actual_button.clicked.connect(() => { set_zoom(1.0); });
        zoom_controls.append(actual_button);
        var zoom_out = icon_button("zoom-out-symbolic", "Zoom out");
        zoom_out.clicked.connect(() => { set_zoom(AssetPreviewPresenter.zoom_out_target(zoom)); });
        zoom_controls.append(zoom_out);
        zoom_label = new Gtk.Label(AssetPreviewPresenter.FIT_LABEL);
        zoom_label.set_width_chars(5);
        zoom_controls.append(zoom_label);
        var zoom_in = icon_button("zoom-in-symbolic", "Zoom in");
        zoom_in.clicked.connect(() => { set_zoom(AssetPreviewPresenter.zoom_in_target(zoom)); });
        zoom_controls.append(zoom_in);
        controls.append(zoom_controls);
        root.append(controls);

        // They wrap, as the panel can be narrower than all three.
        var actions = new Gtk.FlowBox() {
            selection_mode = Gtk.SelectionMode.NONE,
            column_spacing = 6,
            row_spacing = 6,
            max_children_per_line = 3
        };
        actions.set_margin_bottom(10);
        actions.set_margin_start(4);
        actions.set_margin_end(4);
        var attach = new Gtk.Button.with_label("Attach File…");
        attach.clicked.connect(() => attach_requested());
        actions.append(new PreviewActionCell(attach));
        open_external_button = new Gtk.Button.with_label("Open Externally");
        open_external_button.clicked.connect(() => { open_external_requested(); });
        actions.append(new PreviewActionCell(open_external_button));
        export_button = new Gtk.Button.with_label("Export…");
        export_button.clicked.connect(() => { export_requested(); });
        actions.append(new PreviewActionCell(export_button));
        root.append(actions);
        return root;
    }

    internal void refresh_references(ProjectResource resource) {
        if (preview_resource == resource) {
            linked_cards_button.set_visible(resource.referenced_by_cards.size > 0);
        }
    }

    private void set_header(CardAttachment attachment) {
        original_pdf_title = attachment.title ?? attachment.resource.label;
        resource_label.set_text(attachment.title ?? attachment.resource.label);
        filename_label.set_text(attachment.asset.original_filename);
        preview_resource = attachment.resource;
        refresh_references(attachment.resource);
    }

    internal void set_pdf_title(string? title) {
        if (title == null) return;
        original_pdf_title = title;
        resource_label.set_text(title);
    }

    private void set_fit() {
        pdf_view.set_halign(Gtk.Align.FILL);
        pdf_view.set_valign(Gtk.Align.FILL);
        pdf_view.set_size_request(-1, -1);
        zoom = 0.0;
        picture.set_can_shrink(true);
        picture.set_content_fit(Gtk.ContentFit.CONTAIN);
        picture.set_size_request(-1, -1);
        picture.set_hexpand(true);
        picture.set_vexpand(true);
        zoom_label.set_text(AssetPreviewPresenter.FIT_LABEL);
    }

    private void set_zoom(double requested_zoom) {
        if (pdf_view.page != null) {
            double w, h;
            pdf_view.page.get_size(out w, out h);
            var size = AssetPreviewPresenter.zoom(requested_zoom, (int) w, (int) h);
            zoom = size.zoom;
            pdf_view.set_halign(Gtk.Align.CENTER);
            pdf_view.set_valign(Gtk.Align.CENTER);
            pdf_view.set_size_request(size.width, size.height);
            zoom_label.set_text(size.label);
            return;
        }
        if (texture == null) {
            return;
        }
        var presentation = AssetPreviewPresenter.zoom(
            requested_zoom, ((!) texture).get_width(), ((!) texture).get_height()
        );
        zoom = presentation.zoom;
        picture.set_can_shrink(false);
        picture.set_content_fit(Gtk.ContentFit.CONTAIN);
        picture.set_hexpand(false);
        picture.set_vexpand(false);
        picture.set_size_request(presentation.width, presentation.height);
        zoom_label.set_text(presentation.label);
    }

    private void refresh_navigation_buttons(int selected_index) {
        var state = AssetPreviewPresenter.navigation(selected_index, attachments.size);
        previous_button.set_sensitive(state.previous_enabled);
        next_button.set_sensitive(state.next_enabled);
    }

    private static Gtk.Label centered_label(string text) {
        var label = new Gtk.Label(text);
        label.set_halign(Gtk.Align.CENTER);
        label.set_valign(Gtk.Align.CENTER);
        label.set_margin_start(16);
        label.set_margin_end(16);
        label.add_css_class("dim-label");
        return label;
    }

    private static Gtk.Button icon_button(string icon_name, string tooltip) {
        var button = new Gtk.Button.from_icon_name(icon_name);
        button.set_tooltip_text(tooltip);
        return button;
    }

    private static string format_byte_size(int64 bytes) {
        return GLib.format_size((uint64) bytes);
    }
}

}
