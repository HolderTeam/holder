namespace HolderLinux {

public class TerminalToolView : Object {
    private Gtk.Box terminal_actions_bar; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Button terminal_new_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Notebook terminal_notebook; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private int next_terminal_index = 1;
    private TerminalController controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public Gtk.Widget widget { get; private set; }
    public signal void debug_log_requested(string line);
    public signal void toast_requested(string message);
    public signal void copy_to_card_requested(string text);
    // The last tab was closed, or its program ended.
    public signal void last_closed(bool had_cursor);

    public TerminalToolView() {
        controller = new TerminalController();
        widget = build_terminal_tab();
    }

    public Gtk.Widget? get_actions_widget() {
        return terminal_actions_bar;
    }

    // Starts a shell when none is running, and puts the cursor in the terminal on show.
    public void open() {
        if (terminal_notebook.get_n_pages() == 0) add_terminal_tab();
        focus_terminal();
    }

    private void focus_terminal() {
        var page = terminal_notebook.get_nth_page(terminal_notebook.get_current_page());
        if (page != null) ((!) page).grab_focus();
    }

    public bool is_shell(Gtk.Widget? widget) {
        return widget is Vte.Terminal;
    }

    public void bind_context(Gtk.SingleSelection project_selection,
                             Gtk.SingleSelection card_selection) {
        // VTE terminals retain their independent working directories after launch.
    }

    private Gtk.Widget build_terminal_tab() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
        terminal_actions_bar = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        terminal_new_btn = new Gtk.Button.from_icon_name("list-add-symbolic");
        terminal_new_btn.set_tooltip_text("New Terminal");
        terminal_new_btn.add_css_class("flat");
        terminal_new_btn.clicked.connect(() => {
            add_terminal_tab();
            focus_terminal();
        });
        terminal_actions_bar.append(terminal_new_btn);

        terminal_notebook = new Gtk.Notebook();
        terminal_notebook.set_vexpand(true);
        terminal_notebook.set_hexpand(true);
        terminal_notebook.set_show_border(false);
        terminal_notebook.set_show_tabs(false);

        box.append(terminal_notebook);
        return box;
    }

    private void add_terminal_tab() {
        var terminal = new Vte.Terminal();
        terminal.set_vexpand(true);
        terminal.set_hexpand(true);
        terminal.set_scrollback_lines(10000);
        configure_terminal_interactions(terminal);
        terminal.child_exited.connect(on_child_exited);
        var fallback_title = controller.fallback_title_for_index(next_terminal_index);

        // Once it has its size. On a Mac, the first shell could otherwise show no prompt until the size
        // changed: it waits for its output to be taken, and isn't told when that happens.
        terminal.add_tick_callback((widget, _) => {
            if (widget.get_width() == 0) return Source.CONTINUE;
            start_shell((Vte.Terminal) widget);
            return Source.REMOVE;
        });

        Gtk.Label tab_title_label;
        var tab_label = build_terminal_tab_label(terminal, fallback_title, out tab_title_label);
#if VTE_0_78
        terminal.termprop_changed[Vte.TERMPROP_XTERM_TITLE].connect(() => {
#else
        terminal.window_title_changed.connect(() => {
#endif
            sync_terminal_tab_title(terminal, tab_title_label, fallback_title);
        });
        sync_terminal_tab_title(terminal, tab_title_label, fallback_title);

        next_terminal_index++;
        terminal_notebook.append_page(terminal, tab_label);
        terminal_notebook.set_tab_reorderable(terminal, true);
        terminal_notebook.set_show_tabs(terminal_notebook.get_n_pages() > 1);
        terminal_notebook.set_current_page(terminal_notebook.get_n_pages() - 1);
    }

    private void start_shell(Vte.Terminal terminal) {
        var shell = controller.resolve_shell(Environment.get_variable("SHELL"));
        string[] argv = {shell, null};
        terminal.spawn_async(
            Vte.PtyFlags.DEFAULT,
            null,
            argv,
            null,
            SpawnFlags.SEARCH_PATH,
            null,
            -1,
            null,
            (term, pid, error) => {
                if (error != null) {
                    debug_log_requested("Terminal spawn failed: %s".printf(error.message));
                } else {
                    debug_log_requested("Terminal spawned (pid=%d)".printf((int) pid));
                }
            }
        );
    }

    private void on_child_exited(Vte.Terminal terminal, int status) {
        // Not has_focus, which is false while another program's window is in front.
        var root = terminal.get_root();
        close_terminal_page(terminal, root != null && ((!) root).get_focus() == terminal);
    }

    private void configure_terminal_interactions(Vte.Terminal terminal) {
        var actions = new SimpleActionGroup();

        var copy_action = new SimpleAction("copy", null);
        copy_action.activate.connect(() => {
            terminal.copy_clipboard_format(Vte.Format.TEXT);
        });
        actions.add_action(copy_action);

        var paste_action = new SimpleAction("paste", null);
        paste_action.activate.connect(() => {
            terminal.paste_clipboard();
        });
        actions.add_action(paste_action);

        var select_all_action = new SimpleAction("select-all", null);
        select_all_action.activate.connect(() => {
            terminal.select_all();
        });
        actions.add_action(select_all_action);

        var copy_to_card_action = new SimpleAction("copy-to-card", null);
        copy_to_card_action.activate.connect(() => {
            var text = controller.selected_text_or_null(terminal.get_text_selected(Vte.Format.TEXT));
            if (text == null) {
                toast_requested("Select terminal text first.");
                return;
            }
            copy_to_card_requested(text);
        });
        actions.add_action(copy_to_card_action);

        var copy_all_to_card_action = new SimpleAction("copy-all-to-card", null);
        copy_all_to_card_action.activate.connect(() => {
            terminal.select_all();
            var text = controller.selected_text_or_null(terminal.get_text_selected(Vte.Format.TEXT));
            terminal.unselect_all();
            if (text == null) {
                toast_requested("Terminal has no text to copy.");
                return;
            }
            copy_to_card_requested(text);
        });
        actions.add_action(copy_all_to_card_action);

        terminal.insert_action_group("terminal", actions);

        var menu = new GLib.Menu();
        menu.append("Copy", "terminal.copy");
        menu.append("Paste", "terminal.paste");
        menu.append("Select All", "terminal.select-all");
        menu.append("Copy to Card", "terminal.copy-to-card");
        menu.append("Copy All to Card", "terminal.copy-all-to-card");
        terminal.set_context_menu_model(menu);

        var key_controller = new Gtk.EventControllerKey();
        key_controller.key_pressed.connect((keyval, keycode, state) => {
            if (!MainKey.held_in_terminal(state)) {
                return false;
            }

            if (keyval == Gdk.Key.C || keyval == Gdk.Key.c) {
                terminal.copy_clipboard_format(Vte.Format.TEXT);
                return true;
            }

            if (keyval == Gdk.Key.V || keyval == Gdk.Key.v) {
                terminal.paste_clipboard();
                return true;
            }

            if (keyval == Gdk.Key.A || keyval == Gdk.Key.a) {
                terminal.select_all();
                return true;
            }

            return false;
        });
        terminal.add_controller(key_controller);
    }

    private Gtk.Widget build_terminal_tab_label(Gtk.Widget terminal_page, string title, out Gtk.Label label) {
        var box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
        box.set_size_request(120, -1);
        label = new Gtk.Label(title);
        label.set_xalign(0.0f);
        label.set_hexpand(true);
        label.set_ellipsize(Pango.EllipsizeMode.END);

        var close_btn = new Gtk.Button.from_icon_name("window-close-symbolic");
        close_btn.add_css_class("flat");
        close_btn.set_tooltip_text("Close terminal");
        close_btn.clicked.connect(() => {
            close_terminal_page(terminal_page, true);
        });

        box.append(label);
        box.append(close_btn);
        return box;
    }

    private void sync_terminal_tab_title(Vte.Terminal terminal, Gtk.Label tab_title_label, string fallback_title) {
#if VTE_0_78
        var title = controller.title_or_fallback(
            terminal.get_termprop_string(Vte.TERMPROP_XTERM_TITLE, null), fallback_title
        );
#else
        var title = controller.title_or_fallback(terminal.get_window_title(), fallback_title);
#endif
        tab_title_label.set_text(title);
        tab_title_label.set_tooltip_text(title);
    }

    // A shell that ends by itself must not take the cursor from where somebody is writing.
    private void close_terminal_page(Gtk.Widget page, bool take_cursor) {
        var page_index = terminal_notebook.page_num(page);
        if (page_index < 0) {
            return;
        }

        var on_show = terminal_notebook.get_current_page() == page_index;
        terminal_notebook.remove_page(page_index);
        debug_log_requested("Terminal tab closed");

        var next = controller.page_to_select_after_close(page_index, terminal_notebook.get_n_pages());
        terminal_notebook.set_show_tabs(terminal_notebook.get_n_pages() > 1);
        if (next < 0) {
            last_closed(take_cursor);
        } else {
            if (on_show) terminal_notebook.set_current_page(next);
            if (take_cursor) focus_terminal();
        }
    }
}

}
