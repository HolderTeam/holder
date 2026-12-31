namespace HolderLinux {

// Shows one of the open project's places where the card would be.
public class ProjectPlacesPane : Object {
    private Gtk.Stack stack; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label title; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private NavigationBreadcrumbs trail; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Widget trail_row; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button open_card_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ToolActionBar actions; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gee.HashMap<string, IToolShellAdapter> tools = new Gee.HashMap<string, IToolShellAdapter>();

    private Gtk.ToggleButton pin_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool showing_choice = false;

    public Gtk.Widget widget { get; private set; }
    public string? shown { get; private set; default = null; }

    public signal void trail_activated(int index);
    public signal void open_card_requested();
    public signal void pin_chosen(bool pinned);
    public signal void help_requested(string place_id);

    public ProjectPlacesPane() {
        title = new Gtk.Label("") { xalign = 0.0f, hexpand = true, ellipsize = Pango.EllipsizeMode.END };
        title.add_css_class("title-2");

        var help = new Gtk.Button.from_icon_name("help-about-symbolic") { tooltip_text = "Help" };
        help.add_css_class("flat");
        help.update_property(Gtk.AccessibleProperty.LABEL, "Help", -1);
        help.clicked.connect(() => {
            if (shown != null) help_requested((!) shown);
        });
        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        header.append(title);
        pin_btn = new Gtk.ToggleButton() {
            child = new Adw.ButtonContent() { icon_name = "view-pin-symbolic", label = "Pin" }, visible = false
        };
        pin_btn.update_property(Gtk.AccessibleProperty.LABEL, "Pin", -1);
        pin_btn.toggled.connect(() => {
            if (!showing_choice) pin_chosen(pin_btn.get_active());
        });
        header.append(pin_btn);
        header.append(help);

        trail = new NavigationBreadcrumbs();
        trail.segment_activated.connect((index) => { trail_activated(index); });
        // The trail gives way when the window is narrow, so it doesn't push the side panels out.
        var trail_scroller = new Gtk.ScrolledWindow() { hexpand = true, child = trail.widget };
        trail_scroller.set_policy(Gtk.PolicyType.EXTERNAL, Gtk.PolicyType.NEVER);
        open_card_btn = new Gtk.Button.with_label("Open Card");
        open_card_btn.clicked.connect(() => { open_card_requested(); });
        var row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) { visible = false };
        row.append(trail_scroller);
        row.append(open_card_btn);
        trail_row = row;

        actions = new ToolActionBar();
        stack = new Gtk.Stack() { vexpand = true, hexpand = true, hhomogeneous = false, vhomogeneous = false };
        var scroller = new Gtk.ScrolledWindow() { vexpand = true, child = stack };

        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6) {
            margin_top = 12, margin_bottom = 6, margin_start = 12, margin_end = 12
        };
        box.append(header);
        box.append(trail_row);
        box.append(actions.widget);
        box.append(scroller);
        widget = box;
    }

    internal void add(IToolShellAdapter tool) {
        tools.set(tool.tool_id, tool);
        stack.add_named(tool.get_content_widget(), tool.tool_id);
    }

    public void show(string place_id) {
        var place = ProjectPlace.find(place_id);
        var tool = tools.get(place_id);
        if (place == null || tool == null) return;
        shown = place_id;
        title.set_text(((!) place).title);
        pin_btn.set_tooltip_text("Keep %s open above the card".printf(((!) place).title));
        widget.update_property(Gtk.AccessibleProperty.LABEL, ((!) place).title, -1);
        actions.set_actions_widget(tool.get_actions_widget());
        stack.set_visible_child_name(place_id);
    }

    // Only offered where there is room for both.
    public void set_pinned(bool pinned, bool fits) {
        showing_choice = true;
        pin_btn.set_active(pinned);
        pin_btn.set_visible(fits);
        showing_choice = false;
    }

    public void hide() {
        shown = null;
    }

    // Where in the project this is, from the project down. Nothing to say about the project itself.
    internal void set_trail(string[] labels, bool can_open_card) {
        var segments = new Gee.ArrayList<NavigationBreadcrumbSegment>();
        for (int i = 0; i < labels.length; i++) {
            var is_last = i == labels.length - 1;
            segments.add(new NavigationBreadcrumbSegment(labels[i], false, !is_last, i));
        }
        trail.set_segments(segments);
        trail_row.set_visible(labels.length > 1);
        open_card_btn.set_visible(can_open_card);
    }
}

}
