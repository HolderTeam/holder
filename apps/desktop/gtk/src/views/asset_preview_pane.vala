namespace HolderLinux {

// Draw directly into the visible viewport so fit and zoom work for both text and scanned pages.
internal class PdfPageView : Gtk.DrawingArea {
    public Poppler.Page? page { get; set; }

    public PdfPageView() {
        set_draw_func(draw_page);
    }

    private static void draw_page(Gtk.DrawingArea area, Cairo.Context cr, int width, int height) {
        var page = ((PdfPageView) area).page;
        if (page == null) return;
        double w, h;
        page.get_size(out w, out h);
        if (w <= 0 || h <= 0) return;
        var scale = double.min(width / w, height / h);
        cr.translate((width - w * scale) / 2, (height - h * scale) / 2);
        cr.scale(scale, scale);
        cr.rectangle(0, 0, w, h);
        cr.clip();
        cr.set_source_rgb(1, 1, 1);
        cr.paint();
        page.render(cr);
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
    private Gtk.Label page_label;
    private Gtk.Button previous_page;
    private Gtk.Button next_page;
    private double zoom = 0.0;
    private bool changing_selection = false;
    private Gee.ArrayList<CardAttachment> attachments = new Gee.ArrayList<CardAttachment>();

    public Gtk.Widget widget { get; private set; }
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

    public void set_attachments(Gee.ArrayList<CardAttachment> values, int selected_index = 0) {
        attachments = values;
        // The dropdown selects the first item as soon as one is appended, which would announce a
        // selection nobody made; keep the guard up for the whole rebuild.
        changing_selection = true;
        attachment_names.splice(0, attachment_names.get_n_items(), {});
        foreach (var attachment in attachments) {
            attachment_names.append(attachment.asset.original_filename);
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
        show_loading(attachments[index]);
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
        clear_pdf();
        set_header(attachment);
        open_external_button.set_sensitive(false);
        export_button.set_sensitive(false);
        state_stack.set_visible_child_name("loading");
    }

    public void show_image(CardAttachment attachment, string cached_path) throws Error {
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

    public void show_pdf(CardAttachment attachment, string cached_path, int page_number = 1) {
        set_header(attachment);
        texture = null;
        picture.set_paintable(null);
        try {
            pdf = new Poppler.Document.from_gfile(File.new_for_path(cached_path), null);
            if (pdf.get_n_pages() == 0) throw new IOError.INVALID_DATA("The PDF has no pages.");
            if (page_number < 1 || page_number > pdf.get_n_pages()) {
                throw new IOError.INVALID_DATA("The requested page is no longer in this PDF.");
            }
            set_fit();
            show_pdf_page(page_number - 1);
            state_stack.set_visible_child_name("pdf");
        } catch (Error e) {
            show_error(attachment, "Could not preview this PDF: " + e.message);
        }
        // The verified original can still be opened or exported if decoding fails.
        open_external_button.set_sensitive(true);
        export_button.set_sensitive(true);
    }

    private void show_pdf_page(int index) {
        if (pdf == null || index < 0 || index >= pdf.get_n_pages()) return;
        page_index = index;
        pdf_view.page = pdf.get_page(index);
        page_label.set_text("Page %d of %d".printf(index + 1, pdf.get_n_pages()));
        previous_page.set_sensitive(index > 0);
        next_page.set_sensitive(index + 1 < pdf.get_n_pages());
        if (zoom > 0) set_zoom(zoom);
        pdf_view.queue_draw();
    }

    private void clear_pdf() {
        pdf_view.page = null;
        pdf = null;
    }

    public void show_document(CardAttachment attachment) {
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
        state_stack.set_visible_child_name("error");
    }

    public void show_empty() {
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
        var pdf_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
        pdf_box.append(pdf_scroll);
        var pages = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        pages.set_halign(Gtk.Align.CENTER);
        previous_page = icon_button("go-previous-symbolic", "Previous page");
        previous_page.clicked.connect(() => show_pdf_page(page_index - 1));
        next_page = icon_button("go-next-symbolic", "Next page");
        next_page.clicked.connect(() => show_pdf_page(page_index + 1));
        page_label = new Gtk.Label("");
        pages.append(previous_page);
        pages.append(page_label);
        pages.append(next_page);
        pdf_box.append(pages);
        state_stack.add_named(pdf_box, "pdf");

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
        var fit_button = new Gtk.Button.with_label("Fit");
        fit_button.set_tooltip_text("Fit to preview");
        fit_button.clicked.connect(() => { set_fit(); });
        controls.append(fit_button);
        var actual_button = new Gtk.Button.with_label("100%");
        actual_button.set_tooltip_text("Show at actual size");
        actual_button.clicked.connect(() => { set_zoom(1.0); });
        controls.append(actual_button);
        var zoom_out = icon_button("zoom-out-symbolic", "Zoom out");
        zoom_out.clicked.connect(() => { set_zoom(AssetPreviewPresenter.zoom_out_target(zoom)); });
        controls.append(zoom_out);
        zoom_label = new Gtk.Label(AssetPreviewPresenter.FIT_LABEL);
        zoom_label.set_width_chars(5);
        controls.append(zoom_label);
        var zoom_in = icon_button("zoom-in-symbolic", "Zoom in");
        zoom_in.clicked.connect(() => { set_zoom(AssetPreviewPresenter.zoom_in_target(zoom)); });
        controls.append(zoom_in);
        root.append(controls);

        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        actions.set_margin_bottom(10);
        actions.set_margin_start(10);
        actions.set_margin_end(10);
        actions.set_halign(Gtk.Align.END);
        var attach = new Gtk.Button.with_label("Attach File…");
        attach.clicked.connect(() => attach_requested());
        actions.append(attach);
        open_external_button = new Gtk.Button.with_label("Open Externally");
        open_external_button.clicked.connect(() => { open_external_requested(); });
        actions.append(open_external_button);
        export_button = new Gtk.Button.with_label("Export…");
        export_button.clicked.connect(() => { export_requested(); });
        actions.append(export_button);
        root.append(actions);
        return root;
    }

    internal void refresh_references(ProjectResource resource) {
        if (preview_resource == resource) {
            linked_cards_button.set_visible(resource.referenced_by_cards.size > 0);
        }
    }

    private void set_header(CardAttachment attachment) {
        resource_label.set_text(attachment.resource.label);
        filename_label.set_text(attachment.asset.original_filename);
        preview_resource = attachment.resource;
        refresh_references(attachment.resource);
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
