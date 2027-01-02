using GLib;

namespace HolderLinuxTests {

private Gtk.Widget? nth_child(Gtk.Widget parent, int index) {
    Gtk.Widget? child = parent.get_first_child();
    int i = 0;
    while (child != null) {
        if (i == index) {
            return child;
        }
        child = child.get_next_sibling();
        i++;
    }
    return null;
}

private Gtk.Button? find_button_with_label(Gtk.Widget root, string label) {
    if (root is Gtk.Button) {
        var button = (Gtk.Button) root;
        if (button.get_label() == label) {
            return button;
        }
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        var match = find_button_with_label(child, label);
        if (match != null) {
            return match;
        }
        child = child.get_next_sibling();
    }
    return null;
}

private Gtk.TextView? find_text_view(Gtk.Widget root) {
    if (root is Gtk.TextView) {
        return (Gtk.TextView) root;
    }

    Gtk.Widget? child = root.get_first_child();
    while (child != null) {
        var match = find_text_view(child);
        if (match != null) {
            return match;
        }
        child = child.get_next_sibling();
    }
    return null;
}

private string text_buffer_contents(Gtk.TextBuffer buffer) {
    Gtk.TextIter start;
    Gtk.TextIter end;
    buffer.get_bounds(out start, out end);
    return buffer.get_text(start, end, false);
}

private HolderLinux.Project project() {
    return new HolderLinux.Project("p1", "Project 1", "encrypted_git", "/tmp/p1", 10, 10);
}

private HolderLinux.CardSummary card() {
    return new HolderLinux.CardSummary("c1", "p1", "Card 1", "Card 1.md", 1.0, null, 10, 20);
}

private void assert_project_root_scope(HolderLinux.IToolShellAdapter view, string tool_id, string label) {
    var scope = view.get_scope_snapshot(project(), null);
    assert(scope.tool_id == tool_id);
    assert(scope.tool_label == label);
    assert(scope.project_id == "p1");
    assert(scope.project_label == "Project 1");
    assert(scope.card_id == null);
    assert(scope.card_label == "Overview");
    assert(scope.scope_mode == HolderLinux.ToolScopeMode.PROJECT_ROOT);
}

private void assert_card_scope(HolderLinux.IToolShellAdapter view, string tool_id, string label) {
    var scope = view.get_scope_snapshot(project(), card());
    assert(scope.tool_id == tool_id);
    assert(scope.tool_label == label);
    assert(scope.project_id == "p1");
    assert(scope.card_id == "c1");
    assert(scope.card_label == "Card 1");
    assert(scope.scope_mode == HolderLinux.ToolScopeMode.CARD_FOCUS);
}

private void assert_projects_root_scope(HolderLinux.IToolShellAdapter view, string tool_id, string label) {
    var scope = view.get_scope_snapshot(null, card());
    assert(scope.tool_id == tool_id);
    assert(scope.tool_label == label);
    assert(scope.project_id == null);
    assert(scope.project_label == "Projects");
    assert(scope.card_id == null);
    assert(scope.card_label == "Overview");
    assert(scope.scope_mode == HolderLinux.ToolScopeMode.PROJECTS_ROOT);
}

private void test_navigation_breadcrumbs_renders_and_emits_segment_index() {
    var breadcrumbs = new HolderLinux.NavigationBreadcrumbs();
    var segments = new Gee.ArrayList<HolderLinux.NavigationBreadcrumbSegment>();
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Projects", false, true, 0));
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Project 1", false, true, 1));
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Card 1", true, false, 2));

    int activated = -1;
    breadcrumbs.segment_activated.connect((index) => {
        activated = index;
    });
    breadcrumbs.set_segments(segments);

    var root = breadcrumbs.widget;
    assert(nth_child(root, 0) is Gtk.Button);
    assert(nth_child(root, 1) is Gtk.Label);
    assert(nth_child(root, 2) is Gtk.Button);
    assert(nth_child(root, 3) is Gtk.Label);
    assert(nth_child(root, 4) is Gtk.Label);
    assert(((Gtk.Button) (!) nth_child(root, 0)).get_label() == "Projects");
    assert(((Gtk.Button) (!) nth_child(root, 2)).get_label() == "Project 1");
    assert(((Gtk.Label) (!) nth_child(root, 4)).get_text() == "Card 1");

    ((Gtk.Button) (!) nth_child(root, 2)).clicked();
    assert(activated == 1);

    breadcrumbs.set_segments(new Gee.ArrayList<HolderLinux.NavigationBreadcrumbSegment>());
    assert(root.get_first_child() == null);
}

private void test_navigation_breadcrumbs_style_each_segment_kind() {
    var breadcrumbs = new HolderLinux.NavigationBreadcrumbs();
    var segments = new Gee.ArrayList<HolderLinux.NavigationBreadcrumbSegment>();
    // (label, emphasized, clickable, index): all four combinations, in order.
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Link", false, true, 0));
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Current link", true, true, 1));
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Plain", false, false, 2));
    segments.add(new HolderLinux.NavigationBreadcrumbSegment("Current", true, false, 3));
    breadcrumbs.set_segments(segments);

    var root = breadcrumbs.widget;
    // Segments sit at even positions with a separator label between each pair.
    var link = (!) nth_child(root, 0);
    var current_link = (!) nth_child(root, 2);
    var plain = (!) nth_child(root, 4);
    var current = (!) nth_child(root, 6);
    assert(link is Gtk.Button && current_link is Gtk.Button);
    assert(plain is Gtk.Label && current is Gtk.Label);
    assert(link.has_css_class("flat") && link.has_css_class("heading") && !link.has_css_class("title-5"));
    assert(current_link.has_css_class("flat") && current_link.has_css_class("title-5")
           && !current_link.has_css_class("heading"));
    assert(plain.has_css_class("heading") && !plain.has_css_class("title-5"));
    assert(current.has_css_class("title-5") && !current.has_css_class("heading"));
    var separator = (!) nth_child(root, 1);
    assert(separator.has_css_class("dim-label"));
    assert(nth_child(root, 7) == null);
}

private void test_search_entry_text_provider_reads_the_live_entry_text() {
    var entry = new Gtk.SearchEntry();
    HolderLinux.ITextProvider provider = new HolderLinux.SearchEntryTextProvider(entry);
    assert(provider.get_text() == "");

    entry.set_text("find me");
    assert(provider.get_text() == "find me");
    entry.set_text("");
    assert(provider.get_text() == "");
}

private void test_windows_monospace_uses_gtks_switch_off_windows_and_a_css_class_on_it() {
    // Off Windows the view just turns on GTK's own monospace face.
    var native = new Gtk.TextView();
    assert(!native.get_monospace());
    HolderLinux.WindowsMonospace.apply_for_platform(native, false, Gdk.Display.get_default());
    assert(native.get_monospace());
    assert(!native.has_css_class("holder-windows-monospace"));

    HolderLinux.WindowsMonospace.css_installed = false;
    // With no display the class is still added, but there is nowhere to install the stylesheet.
    var no_display = new Gtk.TextView();
    HolderLinux.WindowsMonospace.apply_for_platform(no_display, true, null);
    assert(no_display.has_css_class("holder-windows-monospace"));
    assert(!no_display.get_monospace());
    assert(!HolderLinux.WindowsMonospace.css_installed);

    // With a display the stylesheet is installed once and every view gets the class.
    var first = new Gtk.TextView();
    HolderLinux.WindowsMonospace.apply_for_platform(first, true, Gdk.Display.get_default());
    assert(first.has_css_class("holder-windows-monospace"));
    assert(HolderLinux.WindowsMonospace.css_installed);

    var second = new Gtk.TextView();
    HolderLinux.WindowsMonospace.apply_for_platform(second, true, Gdk.Display.get_default());
    assert(second.has_css_class("holder-windows-monospace"));
    assert(HolderLinux.WindowsMonospace.css_installed);
    HolderLinux.WindowsMonospace.css_installed = false;
}

private void test_windows_text_is_as_large_as_in_windows_own_apps() {
    assert(HolderLinux.WindowsTextSize.enlarged("Segoe UI 9", 1) == "Segoe UI 10.5");
    // Another font, and larger text, chosen in Windows.
    assert(HolderLinux.WindowsTextSize.enlarged("Verdana Bold 12", 1) == "Verdana Bold 14");
    assert(HolderLinux.WindowsTextSize.enlarged("Segoe UI 12px", 1) == "Segoe UI 14px");
    assert(HolderLinux.WindowsTextSize.enlarged("Segoe UI", 1.4) == "Segoe UI");

    var settings = Gtk.Settings.get_default();
    settings.gtk_font_name = "Sans 12";
    HolderLinux.WindowsTextSize.apply(settings, null);
    assert(settings.gtk_font_name == "Sans 14");
    settings.reset_property("gtk-font-name");
}

private string windows_text_on(int width, int height, int width_mm, int height_mm, double scaling) {
    return HolderLinux.WindowsTextSize.enlarged(
        "Segoe UI 9", HolderLinux.WindowsTextSize.enlargement(width, height, width_mm, height_mm, scaling)
    );
}

private void test_windows_text_is_larger_where_the_dots_are_small() {
    // A 27-inch screen with 4K, upright too. Where Windows enlarges text itself, that is enough.
    assert(windows_text_on(3840, 2160, 597, 336, 1) == "Segoe UI 14.5");
    assert(windows_text_on(2160, 3840, 336, 597, 1) == "Segoe UI 14.5");
    assert(windows_text_on(3840, 2160, 597, 336, 1.25) == "Segoe UI 11.5");
    assert(windows_text_on(3840, 2160, 597, 336, 1.5) == "Segoe UI 10.5");
    // 24 inches with 1080p, a 55-inch television with 4K, and an old 15-inch screen.
    assert(windows_text_on(1920, 1080, 531, 299, 1) == "Segoe UI 10.5");
    assert(windows_text_on(3840, 2160, 1210, 680, 1) == "Segoe UI 10.5");
    assert(windows_text_on(1024, 768, 304, 228, 1) == "Segoe UI 10.5");
    // Laptops: 14 inches with 1080p, 13 with 4K, and a small one on which large text wouldn't fit.
    assert(windows_text_on(1920, 1080, 309, 174, 1) == "Segoe UI 14");
    assert(windows_text_on(3840, 2160, 294, 165, 1) == "Segoe UI 16");
    assert(windows_text_on(1280, 720, 180, 101, 1) == "Segoe UI 11");
    // Projectors make up a size, or give none.
    assert(windows_text_on(3840, 2160, 160, 90, 1) == "Segoe UI 10.5");
    assert(windows_text_on(1920, 1080, 0, 0, 1) == "Segoe UI 10.5");
    // Somebody already made the text larger in Windows.
    assert(HolderLinux.WindowsTextSize.enlarged("Segoe UI 12", 1.385) == "Segoe UI 14.5");
    assert(HolderLinux.WindowsTextSize.enlarged("Segoe UI 18", 1.385) == "Segoe UI 21");
}

private void test_the_debug_log_fills_and_clears() {
    var log = new HolderLinux.DebugLog();
    log.append("first line");
    log.append("second line");
    assert(log.text().contains("] first line\n["));
    assert(log.text().has_suffix("] second line\n"));
    log.clear();
    assert(log.text() == "");

    // Clearing it clears the activity log as well, and the other way round.
    var store = new HolderLinux.ActivityLogStore();
    store.append("test.kind", "something happened");
    log.bind_activity_log(store);
    log.append("third line");
    log.clear();
    assert(store.snapshot().size == 0 && log.text() == "");
    log.append("fourth line");
    store.clear();
    assert(log.text() == "");
}

private void test_the_debug_log_folds_repeats() {
    var log = new HolderLinux.DebugLog();
    log.append("again");
    log.append("again");
    log.append("again");
    log.append("other");
    log.append("again");
    var lines = log.text().split("\n");
    assert(lines.length == 4);
    assert(Regex.match_simple("\\] again \\(×3, last \\d\\d:\\d\\d:\\d\\d\\)$", lines[0]) && lines[1].has_suffix("] other") && lines[2].has_suffix("] again"));
    log.clear();
    log.append("again");
    assert(log.text().has_suffix("] again\n"));
}

private void test_the_debug_log_only_listens_to_the_activity_log_bound_last() {
    var log = new HolderLinux.DebugLog();
    var first = new HolderLinux.ActivityLogStore();
    var second = new HolderLinux.ActivityLogStore();
    log.bind_activity_log(first);
    log.bind_activity_log(second);
    log.append("still here");
    first.clear();
    assert(log.text().contains("still here"));
    second.clear();
    assert(log.text() == "");
}

public static int main(string[] args) {
    Test.init(ref args);
    if (!Gtk.init_check()) {
        stdout.printf("Skipping small toolbox view tests: GTK display is unavailable.\n");
        return 0;
    }
    Adw.init();

    Test.add_func("/holder/navigation-breadcrumbs/render-and-activate",
                  test_navigation_breadcrumbs_renders_and_emits_segment_index);
    Test.add_func("/holder/navigation-breadcrumbs/segment-styles", test_navigation_breadcrumbs_style_each_segment_kind);
    Test.add_func("/holder/search-entry-text-provider/reads-live-text", test_search_entry_text_provider_reads_the_live_entry_text);
    Test.add_func("/holder/windows-monospace/platform-branches", test_windows_monospace_uses_gtks_switch_off_windows_and_a_css_class_on_it);
    Test.add_func("/holder/windows-text-size/enlarged", test_windows_text_is_as_large_as_in_windows_own_apps);
    Test.add_func("/holder/windows-text-size/dense-screens", test_windows_text_is_larger_where_the_dots_are_small);
    Test.add_func("/holder/debug-log/fills-and-clears", test_the_debug_log_fills_and_clears);
    Test.add_func("/holder/debug-log/repeats", test_the_debug_log_folds_repeats);
    Test.add_func("/holder/debug-log/bound-last", test_the_debug_log_only_listens_to_the_activity_log_bound_last);
    return Test.run();
}

}
