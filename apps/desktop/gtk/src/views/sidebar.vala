namespace HolderLinux {

public class SidebarPane : Object {
    private static bool css_installed = false;
    public Gtk.Widget widget { get; private set; }
    private Gtk.ListView project_list; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ListView card_list; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // Vala's binding calls it deprecated, which GTK doesn't.
    [CCode(cname = "gtk_style_context_add_provider_for_display", cheader_filename = "gtk/gtk.h")]
    private static extern void gtk_style_context_add_provider_for_display(
        Gdk.Display display, Gtk.StyleProvider provider, uint priority
    );

    private string? open_place = null; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label threads_title; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ScrolledWindow thread_scroll; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button missing_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button use_my_home_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    // Someone clicked a thread, even if it was already the selected one.
    public signal void ai_thread_opened();
    public signal void card_move_to_trash_requested(string card_id);
    public signal void card_context_selection_requested(string card_id);
    public signal void card_create_child_requested(string card_id);
    public signal void card_print_requested(string card_id);
    public signal void card_email_requested(string card_id);
    public signal void card_move_to_project_requested(string card_id);
    public signal void project_settings_requested(string project_id);
    public signal void place_requested(string place_id);
    // Clicked, even if it was already the open one.
    public signal void project_clicked(string project_id);
    public signal void card_clicked(string card_id);

    public SidebarPane(Gtk.SelectionModel project_selection,
                       Gtk.SelectionModel card_selection,
                       Gtk.SelectionModel ai_thread_selection) {
        ensure_css();
        widget = build_ui(project_selection, card_selection, ai_thread_selection);
        ai_thread_selection.items_changed.connect((position, removed, added) => {
            update_ai_threads_visibility(ai_thread_selection);
        });
        update_ai_threads_visibility(ai_thread_selection);
    }

    private Gtk.Widget build_ui(Gtk.SelectionModel project_selection,
                                Gtk.SelectionModel card_selection,
                                Gtk.SelectionModel ai_thread_selection) {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        box.add_css_class("navigation-sidebar");
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_start(8);
        box.set_margin_end(8);

        var sidebar_header = new Adw.HeaderBar();
        if (PLATFORM == "darwin") {
            // The native window controls overlap the inset sidebar header.
            sidebar_header.add_css_class("flat"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: macOS-only branch, unreachable on the Linux coverage run
        }
        sidebar_header.set_show_start_title_buttons(false);
        sidebar_header.set_show_end_title_buttons(false);
        sidebar_header.set_title_widget(new Gtk.Label("Holder"));
        box.append(sidebar_header);

        var projects_title = new Gtk.Label("Projects") { xalign = 0.0f };
        projects_title.add_css_class("heading");
        box.append(projects_title);

        var project_factory = new Gtk.SignalListItemFactory();
        project_factory.setup.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var row = new ProjectRow();
            unowned Gtk.ListItem shown = list_item;
            row.project_clicked.connect(() => {
                var project = shown.get_item() as Project;
                if (project != null) project_clicked(((!) project).project_id);
            });
            row.place_requested.connect((place_id) => { place_requested(place_id); });
            list_item.set_child(row);
            list_item.notify["selected"].connect((changed, _) => {
                var changed_item = (Gtk.ListItem) changed;
                ((ProjectRow) changed_item.get_child()).set_open(changed_item.selected);
            });
        });
        project_factory.bind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var project = list_item.get_item() as Project;
            var row = (ProjectRow) list_item.get_child();
            row.set_project(
                project != null ? ((!) project).label : "",
                project != null && ((!) project).is_only_here,
                project != null ? project_menu((!) project) : null
            );
            row.set_open(list_item.selected);
            row.set_open_place(open_place);
            if (project != null) {
                var watch = ((!) project).notify["git-remote-url"].connect((changed, _) => {
                    row.set_only_here(((Project) changed).is_only_here);
                });
                list_item.set_data<ulong>("server-watch", watch);
            }
        });
        project_factory.unbind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var project = list_item.get_item() as Project;
            var watch = list_item.steal_data<ulong>("server-watch");
            if (project != null && watch != 0) ((!) project).disconnect(watch);
        });

        var project_actions = new SimpleActionGroup();
        var settings_action = new SimpleAction("settings", VariantType.STRING);
        settings_action.activate.connect((id) => { project_settings_requested(((!) id).get_string()); });
        project_actions.add_action(settings_action);
        box.insert_action_group("project", project_actions);

        project_list = new Gtk.ListView(project_selection, project_factory);
        project_list.add_css_class("project-list");
        project_list.set_vexpand(false);
        project_list.activate.connect((position) => {
            var project = project_selection.get_item(position) as Project;
            if (project != null) project_clicked(((!) project).project_id);
        });

        var project_scroll = new Gtk.ScrolledWindow();
        project_scroll.set_propagate_natural_height(true);
        project_scroll.set_max_content_height(460);
        project_scroll.set_vexpand(false);
        project_scroll.set_child(project_list);
        box.append(project_scroll);

        // Shown only when a project should be here and isn't.
        missing_btn = new Gtk.Button() { visible = false, halign = Gtk.Align.START };
        missing_btn.add_css_class("flat");
        missing_btn.add_css_class("caption");
        missing_btn.set_action_name("win.show-missing-projects");
        box.append(missing_btn);

        // Shown only while nothing was made here: someone new has no use for it.
        use_my_home_btn = new Gtk.Button.with_label("I already use Holder…") {
            visible = false, halign = Gtk.Align.START, tooltip_text = "Import my existing data"
        };
        use_my_home_btn.add_css_class("flat");
        use_my_home_btn.add_css_class("caption");
        use_my_home_btn.add_css_class("dim-label");
        use_my_home_btn.set_action_name("win.use-my-home");
        box.append(use_my_home_btn);

        threads_title = new Gtk.Label("AI Threads") { xalign = 0.0f };
        threads_title.add_css_class("heading");
        box.append(threads_title);

        var thread_factory = new Gtk.SignalListItemFactory();
        thread_factory.setup.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var row = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
            var title = new Gtk.Label("") { xalign = 0.0f };
            title.add_css_class("title-5");
            title.set_ellipsize(Pango.EllipsizeMode.END);
            var updated = new Gtk.Label("") { xalign = 0.0f };
            updated.add_css_class("dim-label");
            updated.add_css_class("caption");
            row.append(title);
            row.append(updated);
            list_item.set_child(row);
        });
        thread_factory.bind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var thread = list_item.get_item() as AiThreadSummary;
            var row = list_item.get_child() as Gtk.Box;
            var title = row.get_first_child() as Gtk.Label;
            var updated = title.get_next_sibling() as Gtk.Label;
            if (thread == null) {
                title.set_text("");
                updated.set_text("");
                return;
            }
            title.set_text(thread.title);
            updated.set_text("Updated %s".printf(format_relative_time(thread.updated_at)));
        });

        var thread_list = new Gtk.ListView(ai_thread_selection, thread_factory);
        thread_list.set_vexpand(false);
        thread_list.activate.connect(() => ai_thread_opened());
        var thread_click = new Gtk.GestureClick();
        thread_click.set_button(Gdk.BUTTON_PRIMARY);
        thread_click.set_propagation_phase(Gtk.PropagationPhase.CAPTURE);
        // Take the list from the gesture: capturing it, the list would keep itself.
        thread_click.released.connect((gesture, n_press, x, y) => {
            var list = gesture.get_widget();
            var clicked = list.pick(x, y, Gtk.PickFlags.DEFAULT);
            if (clicked != null && clicked != list) ai_thread_opened();
        });
        thread_list.add_controller(thread_click);
        thread_scroll = new Gtk.ScrolledWindow();
        thread_scroll.set_propagate_natural_height(true);
        thread_scroll.set_max_content_height(216);
        thread_scroll.set_vexpand(false);
        thread_scroll.set_child(thread_list);
        box.append(thread_scroll);

        var cards_title = new Gtk.Label("Cards") { xalign = 0.0f };
        cards_title.add_css_class("heading");
        box.append(cards_title);

        var card_factory = new Gtk.SignalListItemFactory();
        card_factory.setup.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var row = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
            var title = new Gtk.Label("") { xalign = 0.0f };
            title.add_css_class("title-5");
            title.set_ellipsize(Pango.EllipsizeMode.END);
            var updated = new Gtk.Label("") { xalign = 0.0f };
            updated.add_css_class("dim-label");
            updated.add_css_class("caption");
            row.append(title);
            row.append(updated);
            list_item.set_child(row);

            var context_click = new Gtk.GestureClick();
            context_click.set_button(Gdk.BUTTON_SECONDARY);
            context_click.pressed.connect((n_press, x, y) => {
                if (n_press != 1) {
                    return;
                }
                var card_id = row.get_data<string>("sidebar-card-id");
                if (card_id == null || card_id.strip().length == 0) {
                    return;
                }
                card_context_selection_requested(card_id);
                show_card_menu_at(row, card_id, x, y);
            });
            row.add_controller(context_click);

            // Choosing the card that is already chosen changes no selection, but can lead back to it.
            var click = new Gtk.GestureClick();
            click.set_button(Gdk.BUTTON_PRIMARY);
            click.released.connect((gesture, n_press, x, y) => {
                card_clicked(gesture.get_widget().get_data<string>("sidebar-card-id") ?? "");
            });
            row.add_controller(click);
        });
        card_factory.bind.connect((item) => {
            var list_item = (Gtk.ListItem) item;
            var card = list_item.get_item() as CardSummary;
            var row = list_item.get_child() as Gtk.Box;
            var title = row.get_first_child() as Gtk.Label;
            var updated = title.get_next_sibling() as Gtk.Label;
            if (card == null) {
                title.set_text("");
                updated.set_text("");
                row.set_data<string>("sidebar-card-id", "");
                return;
            }
            title.set_text(card.title);
            updated.set_text("Updated %s".printf(format_relative_time(card.updated_at)));
            row.set_data<string>("sidebar-card-id", card.card_id);
        });

        card_list = new Gtk.ListView(card_selection, card_factory);
        card_list.set_vexpand(true);
        card_list.add_css_class("sidebar-cards");
        card_list.activate.connect((position) => {
            var card = card_selection.get_item(position) as CardSummary;
            if (card != null) card_clicked(((!) card).card_id);
        });

        var card_scroll = new Gtk.ScrolledWindow();
        card_scroll.set_vexpand(true);
        card_scroll.set_child(card_list);
        box.append(card_scroll);

        var card_keys = new Gtk.EventControllerKey();
        card_keys.key_pressed.connect((keyval, keycode, state) => {
            if (keyval != Gdk.Key.Delete && keyval != Gdk.Key.KP_Delete) {
                return false;
            }
            var single = card_selection as Gtk.SingleSelection;
            if (single == null) {
                return false;
            }
            var selected_card = single.get_selected_item() as CardSummary;
            if (selected_card == null) {
                return false;
            }
            card_move_to_trash_requested(selected_card.card_id);
            return true;
        });
        card_list.add_controller(card_keys);

        return box;
    }

    // Home is private to one person, so sharing it isn't offered.
    private static GLib.Menu project_menu(Project project) {
        var menu = new GLib.Menu();
        string[] entries = {};
        if (project.can_be_shared) entries += "Share Project…";
        entries += "Project Settings…";
        foreach (var name in entries) {
            var entry = new GLib.MenuItem(name, null);
            entry.set_action_and_target_value("project.settings", new Variant.string(project.project_id));
            menu.append_item(entry);
        }
        return menu;
    }

    // Which of the open project's places is on show, or null for a card. The card can be there too.
    public void set_open_place(string? place_id, bool card_in_view = false) {
        open_place = place_id;
        for (var item = project_list.get_first_child(); item != null; item = item.get_next_sibling()) {
            var row = item.get_first_child() as ProjectRow;
            if (row != null) ((!) row).set_open_place(place_id);
        }
        if (place_id != null && !card_in_view) {
            card_list.add_css_class("at-place");
        } else {
            card_list.remove_css_class("at-place");
        }
    }

    private static void ensure_css() {
        if (css_installed) return;
        var display = Gdk.Display.get_default();
        if (display == null) return; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the sidebar's tests need a display, or they skip
        var provider = new Gtk.CssProvider();
        provider.load_from_string("""
            .project-list > row, .project-list > row:hover, .project-list > row:selected {
                background: none;
                padding: 0;
            }
            .project-line {
                padding: 6px 8px;
                border-radius: 6px;
            }
            .project-line:hover { background-color: alpha(currentColor, 0.05); }
            .project-line.open { background-color: alpha(currentColor, 0.1); }
            .project-line.open.at-place { background: none; }
            .project-places { margin: 2px 0 6px 12px; }
            .project-places > button { padding: 4px 10px; font-weight: normal; }
            .sidebar-cards.at-place > row:selected { background: none; }
        """);
        gtk_style_context_add_provider_for_display(display, provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION);
        css_installed = true;
    }

    // Says that some projects aren't here, or nothing for "".
    public void set_missing_projects_summary(string summary) {
        missing_btn.set_label(summary);
        missing_btn.set_visible(summary != "");
    }

    public void set_use_my_home_offered(bool offered) {
        use_my_home_btn.set_visible(offered);
    }

    private void update_ai_threads_visibility(Gtk.SelectionModel ai_thread_selection) {
        bool has_threads = ai_thread_selection.get_n_items() > 0;
        threads_title.set_visible(has_threads);
        thread_scroll.set_visible(has_threads);
    }

    private string format_relative_time(int64 timestamp) {
        return TextUtils.format_relative_time(new DateTime.now_utc().to_unix(), timestamp);
    }

    // Every card menu is parented to its row and GTK keeps it there until it is unparented, so drop
    // the previous one before making the next.
    private static void remove_card_menus(Gtk.Widget row_widget) {
        var child = row_widget.get_first_child();
        while (child != null) {
            var next = ((!) child).get_next_sibling();
            if (child is Gtk.Popover) {
                ((!) child).unparent();
            }
            child = next;
        }
    }

    private void show_card_menu_at(Gtk.Widget row_widget, string card_id, double x, double y) {
        remove_card_menus(row_widget);
        var popover = new Gtk.Popover();
        popover.set_autohide(true);
        popover.set_parent(row_widget);

        var menu_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        var child_btn = new Gtk.Button.with_label("Create Child Card");
        child_btn.add_css_class("flat");
        child_btn.clicked.connect(() => {
            popover.popdown();
            card_create_child_requested(card_id);
        });
        menu_box.append(child_btn);

        var print_btn = new Gtk.Button.with_label("Print…");
        print_btn.add_css_class("flat");
        print_btn.clicked.connect(() => {
            popover.popdown();
            card_print_requested(card_id);
        });
        menu_box.append(print_btn);

        var email_btn = new Gtk.Button.with_label("Send by Email…");
        email_btn.add_css_class("flat");
        email_btn.clicked.connect(() => {
            popover.popdown();
            card_email_requested(card_id);
        });
        menu_box.append(email_btn);

        var move_to_project_btn = new Gtk.Button.with_label("Move to Another Project…");
        move_to_project_btn.add_css_class("flat");
        move_to_project_btn.clicked.connect(() => {
            popover.popdown();
            card_move_to_project_requested(card_id);
        });
        menu_box.append(move_to_project_btn);

        var trash_btn = new Gtk.Button.with_label("Move to Trash");
        trash_btn.add_css_class("flat");
        trash_btn.clicked.connect(() => {
            popover.popdown();
            card_move_to_trash_requested(card_id);
        });
        menu_box.append(trash_btn);
        popover.set_child(menu_box);

        var rect = Gdk.Rectangle();
        rect.x = (int) x;
        rect.y = (int) y;
        rect.width = 1;
        rect.height = 1;
        popover.set_pointing_to(rect);
        popover.popup();
    }
}

}
