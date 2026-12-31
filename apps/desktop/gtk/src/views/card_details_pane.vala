namespace HolderLinux {

// What there is to know about the open card, beside it: its links, tags and history.
public class CardDetailsPane : Object {
    private Gtk.Stack stack; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ConnectionsToolView connections; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private TagsToolView tags; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private HistoryToolView history; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool shown = false;

    public Gtk.Widget widget { get; private set; }

    public CardDetailsPane(ConnectionsToolView connections, TagsToolView tags, HistoryToolView history) {
        this.connections = connections;
        this.tags = tags;
        this.history = history;

        stack = new Gtk.Stack();
        stack.set_vexpand(true);
        stack.set_hhomogeneous(false);
        var refresh = history.get_actions_widget();
        if (refresh != null) ((!) refresh).set_halign(Gtk.Align.END);
        stack.add_titled(connections.links_widget, "links", "Links");
        stack.add_titled(page(tags.get_actions_widget(), tags.widget), "tags", "Tags");
        stack.add_titled(page(refresh, history.widget), "history", "History");
        stack.notify["visible-child"].connect(() => { apply_visibility(); });

        var switcher = new Gtk.StackSwitcher();
        switcher.set_stack(stack);
        switcher.set_hexpand(true);
        switcher.add_css_class("card-details-tabs");
        switcher.update_property(Gtk.AccessibleProperty.LABEL, "Card Details pages", -1);

        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        root.set_margin_top(6);
        root.set_margin_bottom(6);
        root.set_margin_start(6);
        root.set_margin_end(6);
        root.update_property(Gtk.AccessibleProperty.LABEL, "Card Details", -1);
        root.append(switcher);
        root.append(stack);
        widget = root;
    }

    private static Gtk.Widget page(Gtk.Widget? actions, Gtk.Widget content) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        if (actions != null) {
            box.append((!) actions);
        }
        box.append(content);
        return box;
    }

    public void set_shown(bool shown) {
        this.shown = shown;
        apply_visibility();
    }

    public void show_page(string name) {
        stack.set_visible_child_name(name);
    }

    public string page_name() {
        return stack.get_visible_child_name() ?? "links";
    }

    // Only the page on show reads anything.
    private void apply_visibility() {
        var name = page_name();
        connections.set_links_visible(shown && name == "links");
        tags.set_tool_visible(shown && name == "tags");
        history.set_tool_visible(shown && name == "history");
    }
}

}
