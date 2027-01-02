namespace HolderLinux {

private delegate void ActionCallback();

internal interface IWindowActionSink : Object {
    public abstract void on_refresh_requested();
    public abstract void on_save_requested();
    public abstract void on_new_project_requested();
    public abstract void on_open_shared_project_requested();
    public abstract void on_show_missing_projects_requested();
    public abstract void on_use_my_home_requested();
    public abstract void on_add_device_requested();
    public abstract void on_save_recovery_file_requested();
    public abstract void on_new_card_requested();
    public abstract void on_flowboard_new_child_card_requested();
    public abstract void on_move_card_to_project_requested();
    public abstract void on_move_selected_card_to_trash_requested();
    public abstract void on_toggle_terminal_requested();
    public abstract void on_toggle_panel_requested(string panel);
    public abstract void on_format_requested(string accelerator);
    public abstract void on_find_replace_requested();
    public abstract void on_print_requested();
    public abstract void on_email_card_requested();
    public abstract void on_show_preferences_requested();
    public abstract void on_show_about_requested();
}

internal class WindowActionBinder : Object {
    private const string[] FOR_A_CARD = { "print", "email-card", "move-card-to-project", "move-selected-card-to-trash" };
    // These two deal with a dialog that is open already.
    private const string[] IN_FRONT_OF_DIALOGS = { "show-preferences", "show-about" };

    private const string[] PANELS = { "sidebar", "search", "editor", "card-details", "asset-preview", "assistant" };

    private GLib.ActionMap action_map; // LCOV_EXCL_LINE: field declaration-only coverage artifact
    private IWindowActionSink sink; // LCOV_EXCL_LINE: field declaration-only coverage artifact
    private string[] names = {};

    public WindowActionBinder(GLib.ActionMap action_map, IWindowActionSink sink) {
        this.action_map = action_map;
        this.sink = sink;
    }

    public void bind() {
        bind_action("refresh", () => {
            sink.on_refresh_requested();
        });
        bind_action("save", () => {
            sink.on_save_requested();
        });
        bind_action("new-project", () => {
            sink.on_new_project_requested();
        });
        bind_action("open-shared-project", () => {
            sink.on_open_shared_project_requested();
        });
        bind_action("show-missing-projects", () => {
            sink.on_show_missing_projects_requested();
        });
        bind_action("save-recovery-file", () => {
            sink.on_save_recovery_file_requested();
        });
        bind_action("use-my-home", () => {
            sink.on_use_my_home_requested();
        });
        bind_action("add-device", () => {
            sink.on_add_device_requested();
        });
        bind_action("new-card", () => {
            sink.on_new_card_requested();
        });
        bind_action("flowboard-new-child-card", () => {
            sink.on_flowboard_new_child_card_requested();
        });
        bind_action("move-card-to-project", () => {
            sink.on_move_card_to_project_requested();
        });
        bind_action("move-selected-card-to-trash", () => {
            sink.on_move_selected_card_to_trash_requested();
        });
        bind_action("toggle-terminal", () => {
            sink.on_toggle_terminal_requested();
        });
        foreach (var panel in PANELS) bind_panel(panel);
        // What to do is said with its key, as the buttons above the card do.
        var format = new SimpleAction("format", VariantType.STRING);
        format.activate.connect((accelerator) => { sink.on_format_requested(((!) accelerator).get_string()); });
        add(format);
        bind_action("find-replace", () => {
            sink.on_find_replace_requested();
        });
        bind_action("print", () => {
            sink.on_print_requested();
        });
        bind_action("email-card", () => {
            sink.on_email_card_requested();
        });
        bind_action("show-preferences", () => {
            sink.on_show_preferences_requested();
        });
        bind_action("show-about", () => {
            sink.on_show_about_requested();
        });
    }

    // For a menu bar, which can also be reached with a dialog open, or without a card: what then does
    // nothing, or would open behind the dialog, is grey. So is what the window names itself.
    public void set_available(bool dialog_open, bool card_open, string[] unavailable = {}) {
        foreach (var name in names) {
            ((SimpleAction) (!) action_map.lookup_action(name)).set_enabled(
                (!dialog_open || name in IN_FRONT_OF_DIALOGS) && (card_open || !(name in FOR_A_CARD)) && !(name in unavailable));
        }
    }

    private void bind_action(string name, owned ActionCallback callback) {
        var action = new SimpleAction(name, null);
        action.activate.connect(() => {
            callback();
        });
        add(action);
    }

    private void bind_panel(string panel) {
        bind_action("toggle-" + panel, () => {
            sink.on_toggle_panel_requested(panel);
        });
    }

    private void add(SimpleAction action) {
        action_map.add_action(action);
        names += action.name;
    }
}

}
