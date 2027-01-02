namespace HolderLinux {

#if HOLDER_WINDOWS
[CCode (cname = "gdk_win32_surface_get_handle")]
private extern void* window_handle(Gdk.Surface surface);
[CCode (cname = "SetForegroundWindow")]
private extern int set_foreground_window(void* window);
#endif

public class App : Adw.Application {
    private const string DEFAULT_APPLICATION_ID = "team.holder.Holder";

    private int startup_width;
    private int startup_height;
    public bool startup_failed { get; private set; default = false; }
    // The window is about to close for good, but still has to take leave of the backend.
    public signal void closing();

    public static string resolve_application_id() {
        var configured_id = Environment.get_variable("HOLDER_DESKTOP_APPLICATION_ID");
        if (configured_id != null && configured_id.strip() != "") {
            return configured_id;
        }
        return DEFAULT_APPLICATION_ID;
    }

    public App(int startup_width = 0, int startup_height = 0) {
        Object(
            application_id: resolve_application_id(),
            resource_base_path: "/team/holder/Holder",
            flags: ApplicationFlags.DEFAULT_FLAGS
        );
        this.startup_width = startup_width;
        this.startup_height = startup_height;

        var quit_action = new SimpleAction("quit", null);
        quit_action.activate.connect(() => {
            var window = active_window;
            if (window != null) {
                window.close(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: requires display-backed windowing environment
            } else {
                quit();
            }
        });
        add_action(quit_action);
        // The menu under the app's own name on a Mac doesn't reach the window's actions.
        pass_to_window("about", "show-about");
        pass_to_window("preferences", "show-preferences");
        if (PLATFORM == "darwin") startup.connect(() => { menubar = get_menu_by_id("mac-menu-bar"); });

        set_accels_for_action("win.new-card", {MainKey.accel("n")});
        set_accels_for_action("win.new-project", {MainKey.accel("<Shift>n")});
        set_accels_for_action("win.flowboard-new-child-card", {MainKey.accel("<Alt>n")});
        set_accels_for_action("win.find-replace", MainKey.find_replace_accels());
        set_accels_for_action("win.print", {MainKey.accel("p")});
        set_accels_for_action("win.refresh", {MainKey.accel("r")});
        set_accels_for_action("win.save", {MainKey.accel("s")});
        if (PLATFORM == "darwin") set_accels_for_action("win.toggle-sidebar", {"<Control><Meta>s"});
        // Ctrl on a Mac too: there, ⌘` goes to the app's next window.
        set_accels_for_action("win.toggle-terminal", {"<Control>grave"});
        set_accels_for_action("win.show-preferences", {MainKey.accel("comma")});
        set_accels_for_action("app.quit", {MainKey.accel("q")}); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: accelerator normalization branch artifact
    } // LCOV_EXCL_LINE GCOVR_EXCL_LINE: Vala constructor closing brace coverage artifact

#if HOLDER_WINDOWS
    protected override void startup() {
        base.startup();
        WindowsTextSize.apply(Gtk.Settings.get_default());
    }

#endif
    protected override void activate() { // LCOV_EXCL_LINE GCOVR_EXCL_LINE: requires display-backed windowing environment
        var window = this.active_window as MainWindow; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: requires display-backed windowing environment
        if (window == null) { // LCOV_EXCL_LINE GCOVR_EXCL_LINE: requires display-backed windowing environment
            var icon_theme = Gtk.IconTheme.get_for_display(Gdk.Display.get_default());
            // lookup_icon() can recurse indefinitely when even its fallback is absent.
            // Check availability without loading an icon or constructing a window.
            if (!icon_theme.has_icon("image-missing")) {
                stderr.printf("Holder cannot start because required interface icons are missing or cannot be found.\n");
                if (PLATFORM == "darwin") {
                    stderr.printf("Install them with: brew install adwaita-icon-theme\n"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: macOS-only branch, unreachable on the Linux coverage run
                    stderr.printf("For a Homebrew source build, try: XDG_DATA_DIRS=\"$(brew --prefix)/share:/usr/local/share:/usr/share\" ./make.sh\n"); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: macOS-only branch, unreachable on the Linux coverage run
                } else {
                    stderr.printf("Install the Adwaita icon theme using your package manager, or repair your Holder installation.\n");
                }
                stderr.printf("GTK could not find the 'image-missing' fallback icon. Icon search paths:\n");
                foreach (var path in icon_theme.get_search_path()) {
                    stderr.printf("  %s\n", path);
                }
                startup_failed = true;
                quit();
                return;
            }
            window = new MainWindow(this, startup_width, startup_height); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: requires display-backed windowing environment
        }
        window.present(); // LCOV_EXCL_LINE GCOVR_EXCL_LINE LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: display backend side-effect artifact
#if HOLDER_WINDOWS
        // GTK shows a window that's behind others, but doesn't bring it to the front. Windows allows it when
        // a second Holder has just passed that right on (open_holder.c).
        var surface = window.get_surface();
        if (surface != null) set_foreground_window(window_handle((!) surface));
#endif
    }

    private void pass_to_window(string name, string window_action) {
        var action = new SimpleAction(name, null);
        action.activate.connect(() => {
            var window = active_window as Gtk.ApplicationWindow;
            if (window != null) ((!) window).activate_action(window_action, null);
        });
        add_action(action);
    }
}

}
