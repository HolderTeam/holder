namespace HolderLinux {

// A settings dialog with its categories in a sidebar, and a search that finds single settings. When
// it is narrow, the categories fill the dialog and each one opens in their place.
public class SettingsDialog : Adw.Dialog {
    private class CategoryRow : Adw.ActionRow {
        public Adw.PreferencesPage page { get; private set; }

        public CategoryRow(Adw.PreferencesPage page, string summary) {
            this.page = page;
            title = page.title;
            subtitle = summary;
            activatable = true;
            // A page can turn out to have nothing for this project.
            page.bind_property("visible", this, "visible", BindingFlags.SYNC_CREATE);
            var icon = new Gtk.Image.from_icon_name(page.icon_name);
            icon.accessible_role = Gtk.AccessibleRole.PRESENTATION;
            add_prefix(icon);
        }
    }

    private class ResultRow : Adw.ActionRow {
        public CategoryRow category { get; private set; }
        public Gtk.Widget found { get; private set; }

        public ResultRow(CategoryRow category, Gtk.Widget found, string name, string group) {
            this.category = category;
            this.found = found;
            use_markup = false;
            title = name;
            // Two settings can have the same name, such as a language's two downloads.
            subtitle = group == "" || group == category.title
                ? category.title : "%s · %s".printf(category.title, group);
            activatable = true;
        }
    }

    private Adw.ToastOverlay toasts = new Adw.ToastOverlay();
    internal Adw.NavigationSplitView split = new Adw.NavigationSplitView();
    private Adw.NavigationPage content_page;
    private Gtk.Stack pages = new Gtk.Stack();
    private Gtk.Stack sidebar = new Gtk.Stack();
    private Gtk.ListBox categories = new Gtk.ListBox();
    private Gtk.ListBox results = new Gtk.ListBox();
    private Gtk.Widget? to_reveal = null;
    internal Gtk.SearchEntry search { get; private set; }

    public SettingsDialog(string title) {
        Object(title: title, content_width: 860, content_height: 760, width_request: 340, height_request: 300);

        search = new Gtk.SearchEntry() {
            placeholder_text = "Search settings", margin_start = 8, margin_end = 8, margin_bottom = 6
        };
        search.update_property(Gtk.AccessibleProperty.LABEL, "Search settings", -1);
        search.search_changed.connect(show_results);
        search.activate.connect(open_first_result);
        search.stop_search.connect(leave_search);

        categories.add_css_class("navigation-sidebar");
        categories.row_selected.connect(show_selected_category);
        categories.row_activated.connect(open_activated_category);
        results.add_css_class("navigation-sidebar");
        results.selection_mode = Gtk.SelectionMode.NONE;
        results.row_activated.connect(open_result);
        var nothing = new Gtk.Label("No matching settings") { margin_top = 24 };
        nothing.add_css_class("dim-label");
        results.set_placeholder(nothing);
        sidebar.add_named(scrolled(categories), "categories");
        sidebar.add_named(scrolled(results), "results");
        sidebar.vexpand = true;

        var side = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        side.append(search);
        side.append(sidebar);
        split.min_sidebar_width = 220;
        split.max_sidebar_width = 260;
        split.sidebar = new Adw.NavigationPage(with_header(side), title);
        content_page = new Adw.NavigationPage(with_header(pages), title);
        split.content = content_page;
        toasts.child = split;
        child = toasts;

        var narrow = new Adw.Breakpoint(Adw.BreakpointCondition.parse("max-width: 600sp"));
        narrow.add_setter(split, "collapsed", true);
        add_breakpoint(narrow);

        var find = new Gtk.ShortcutController() { propagation_phase = Gtk.PropagationPhase.CAPTURE };
        find.add_shortcut(new Gtk.Shortcut(
            Gtk.ShortcutTrigger.parse_string(MainKey.accel("f")),
            new Gtk.CallbackAction(start_search)
        ));
        add_controller(find);
    }

    // A page may outlive the dialog. It moves here from an earlier dialog that is still closing.
    public void add_category(Adw.PreferencesPage page, string summary) {
        var earlier = page.get_parent() as Gtk.Stack;
        if (earlier != null) ((!) earlier).remove(page);
        pages.add_named(page, page.name);
        var row = new CategoryRow(page, summary);
        categories.append(row);
        if (categories.get_selected_row() == null) {
            categories.select_row(row);
            focus_widget = row;
        }
    }

    public void show_category(string name) {
        for (int i = 0; categories.get_row_at_index(i) != null; i++) {
            var row = (CategoryRow) categories.get_row_at_index(i);
            if (row.page.name != name) continue;
            categories.select_row(row);
            split.show_content = true;
            return;
        }
    }

    public void set_summary(string name, string summary) {
        for (int i = 0; categories.get_row_at_index(i) != null; i++) {
            var row = (CategoryRow) categories.get_row_at_index(i);
            if (row.page.name == name) row.subtitle = summary;
        }
    }

    public string shown_category() {
        return pages.visible_child_name;
    }

    internal void show_message(string message) {
        show_toast(new Adw.Toast(message) { use_markup = false });
    }

    internal void show_toast(Adw.Toast toast) {
        toasts.add_toast(toast);
    }

    private static Gtk.Widget scrolled(Gtk.Widget child) {
        return new Gtk.ScrolledWindow() { child = child, hscrollbar_policy = Gtk.PolicyType.NEVER };
    }

    private static Gtk.Widget with_header(Gtk.Widget child) {
        var view = new Adw.ToolbarView() { content = child };
        view.add_top_bar(new Adw.HeaderBar());
        return view;
    }

    private void show_selected_category(Gtk.ListBoxRow? row) {
        if (row == null) return;
        var page = ((CategoryRow) row).page;
        pages.visible_child = page;
        content_page.title = page.title;
    }

    private void open_activated_category(Gtk.ListBoxRow row) {
        split.show_content = true;
    }

    // Static, as the shortcut would otherwise keep the dialog that keeps it.
    internal static bool start_search(Gtk.Widget widget, Variant? args) {
        var dialog = (SettingsDialog) widget;
        if (!dialog.search.visible) return false;
        dialog.split.show_content = false;
        return dialog.search.grab_focus();
    }

    private void leave_search() {
        if (search.text == "") {
            close();
            return;
        }
        search.text = "";
        categories.get_selected_row().grab_focus();
    }

    // For settings that arrive while the dialog is open.
    internal void search_again() {
        if (search.text.strip() != "") show_results();
    }

    private void show_results() {
        // remove_all() would take the placeholder too.
        for (var row = results.get_row_at_index(0); row != null; row = results.get_row_at_index(0))
            results.remove((!) row);
        var wanted = search.text.strip().casefold();
        sidebar.visible_child_name = wanted == "" ? "categories" : "results";
        if (wanted == "") return;
        for (int i = 0; categories.get_row_at_index(i) != null; i++) {
            var category = (CategoryRow) categories.get_row_at_index(i);
            if (!category.visible) continue;
            // The name of a category finds everything in it.
            find_settings(category, category.page, "", category.title.casefold().contains(wanted) ? "" : wanted);
        }
    }

    // Settings are rows. The title of their group finds all of them. A group with none, such as the
    // editor themes, is a result itself.
    private bool find_settings(CategoryRow category, Gtk.Widget parent, string group_title, string wanted) {
        var has_rows = false;
        for (var child = parent.get_first_child(); child != null; child = child.get_next_sibling()) {
            // The pages that aren't shown keep their visible property, so theirs are found too.
            if (!child.visible) continue;
            var row = child as Adw.PreferencesRow;
            if (row != null) {
                has_rows = true;
                var described = child as Adw.ActionRow;
                add_result(category, child, row.title, described?.subtitle ?? "", group_title, wanted);
                continue;
            }
            var group = child as Adw.PreferencesGroup;
            var title = group?.title ?? group_title;
            var wanted_inside = group != null && title.casefold().contains(wanted) ? "" : wanted;
            var rows_inside = find_settings(category, child, title, wanted_inside);
            if (group != null && !rows_inside)
                add_result(category, child, title, group.description ?? "", "", wanted);
            has_rows = has_rows || rows_inside;
        }
        return has_rows;
    }

    private void add_result(CategoryRow category, Gtk.Widget found, string title, string details,
                            string group, string wanted) {
        var words = "%s\n%s".printf(title, details).casefold();
        if (title != "" && words.contains(wanted))
            results.append(new ResultRow(category, found, title, group));
    }

    private void open_first_result() {
        var first = results.get_row_at_index(0);
        if (search.text.strip() != "" && first != null) open_result((!) first);
    }

    private void open_result(Gtk.ListBoxRow row) {
        var result = (ResultRow) row;
        categories.select_row(result.category);
        split.show_content = true;
        reveal(result.found);
    }

    // Focusing a setting scrolls to it, which has to wait until its page is shown.
    internal void reveal(Gtk.Widget setting) {
        if (to_reveal != null) ((!) to_reveal).map.disconnect(reveal_when_idle);
        to_reveal = setting;
        if (setting.get_mapped()) reveal_when_idle();
        else setting.map.connect(reveal_when_idle);
    }

    private void reveal_when_idle() {
        Idle.add(focus_revealed);
    }

    private bool focus_revealed() {
        if (to_reveal == null) return Source.REMOVE;
        var setting = (!) to_reveal;
        setting.map.disconnect(reveal_when_idle);
        to_reveal = null;
        if (!setting.grab_focus()) setting.child_focus(Gtk.DirectionType.TAB_FORWARD);
        var window = get_root() as Gtk.Window;
        if (window != null) ((!) window).focus_visible = true;
        return Source.REMOVE;
    }
}

}
