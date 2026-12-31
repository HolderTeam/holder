namespace HolderLinux {

internal class WindowLocalInfoLogger : Object, ILocalInfoLogger {
    private ToolboxPane toolbox;

    public WindowLocalInfoLogger(ToolboxPane toolbox) {
        this.toolbox = toolbox;
    }

    public void log_debug(string message) {
        toolbox.log_debug(message);
    }
}

internal class WindowLocalInfoFlowContext : Object, ILocalInfoFlowContext {
    private MainController owner;

    public WindowLocalInfoFlowContext(MainController owner) {
        this.owner = owner;
    }

    public IHolderApi? get_api_client() {
        return owner.get_api_client();
    }
}

internal class WindowLocalInfoViewSink : Object, ILocalInfoViewSink {
    private MainWindow owner;
    // Not when the open card couldn't be saved: then the card stays, with its own title.
    private bool shown = false;

    public WindowLocalInfoViewSink(MainWindow owner) {
        this.owner = owner;
    }

    public void set_editor_state(string text, bool editable) {
        shown = owner.show_page(text);
    }

    public void show_editor_mode() {
        if (shown) owner.show_editor_mode();
    }

    public void update_window_title(string title_text) {
        if (shown) owner.update_window_title(title_text);
    }

    public void set_status(string text) {
        if (shown) owner.set_status(text);
    }

    public void show_error(string title_text, string details) {
        owner.show_error(title_text, details);
    }
}

}
