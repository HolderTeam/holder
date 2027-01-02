namespace HolderLinux {

// The Python that runs scripts. It outlives the Preferences dialog, and follows an installation to its end.
public class ScriptsSettings : Object {
    private const uint POLL_MILLISECONDS = 300;

    private IScriptPythonApi? api;
    private ScriptPythonState? state;
    private string? problem;
    private bool busy;
    private uint poll = 0;
    // Whatever was asked of another daemon, or before something else was, no longer counts.
    private uint generation = 0;

    // Lent to the Preferences dialog while that is open.
    public Adw.PreferencesPage page { get; private set; }
    internal Adw.ActionRow row { get; private set; }
    internal Gtk.Button button { get; private set; }
    internal Gtk.ProgressBar progress { get; private set; }
    internal Adw.AlertDialog? asking;
    public signal void said(string message);

    public ScriptsSettings() {
        page = new Adw.PreferencesPage() {
            name = "scripts", title = "Scripts", icon_name = "system-run-symbolic"
        };
        var group = new Adw.PreferencesGroup() { title = "Python" };
        row = new Adw.ActionRow() { use_markup = false };
        progress = new Gtk.ProgressBar() { valign = Gtk.Align.CENTER, width_request = 120, visible = false };
        progress.update_property(Gtk.AccessibleProperty.LABEL, "Installing Python", -1);
        button = new Gtk.Button() { valign = Gtk.Align.CENTER };
        button.clicked.connect(on_clicked);
        row.add_suffix(progress);
        row.add_suffix(button);
        group.add(row);
        page.add(group);
        page.map.connect(load);
        render();
    }

    public void set_api_client(IScriptPythonApi? backend) {
        if (backend == api) return;
        api = backend;
        generation++;
        state = null;
        problem = null;
        busy = false;
        stop_polling();
        render();
        if (page.get_mapped()) load();
    }

    public void load() {
        if (!busy) ask_daemon.begin(ScriptPythonRequest.READ);
    }

    // For somebody who has already said that they want it.
    public void install() {
        ask_daemon.begin(ScriptPythonRequest.INSTALL);
    }

    private async void ask_daemon(ScriptPythonRequest request) {
        var backend = api;
        if (backend == null) return;
        var asked = ++generation;
        var was_installing = state != null && ((!) state).status == "installing";
        busy = request != ScriptPythonRequest.READ;
        stop_polling();
        render();
        ScriptPythonState? answer = null;
        string? failure = null;
        try {
            answer = yield ((!) backend).script_python(request);
        } catch (Error e) {
            failure = e.message;
        }
        if (asked != generation) return;
        busy = false;
        problem = failure;
        if (answer != null) state = answer;
        // Still shown when it was only asked how far it is: the next answer may come.
        if (failure != null && request != ScriptPythonRequest.READ) said((!) failure);
        if (was_installing && state != null && ((!) state).status == "installed") said("Python is ready");
        render();
        if (state != null && ((!) state).status == "installing") {
            poll = Timeout.add(POLL_MILLISECONDS, () => {
                poll = 0;
                load();
                return Source.REMOVE;
            });
        }
    }

    private void stop_polling() {
        if (poll != 0) Source.remove(poll);
        poll = 0;
    }

    private void render() {
        var status = state != null ? ((!) state).status : "";
        progress.visible = status == "installing";
        button.visible = true;
        button.sensitive = !busy;
        button.remove_css_class("suggested-action");
        if (state == null) {
            row.title = "Python";
            row.subtitle = problem != null ? "Couldn't check whether it is installed" : "Checking…";
            button.label = "Try Again";
            button.visible = problem != null;
            return;
        }
        var python = (!) state;
        if (status == "installed") {
            row.title = "Python %s".printf(python.version);
            row.subtitle = "Runs the scripts. Installed by Holder.";
            button.label = "Remove…";
        } else if (status == "installing") {
            row.title = "Installing Python…";
            var downloading = python.received_bytes < python.download_bytes;
            row.subtitle = downloading
                ? "%s of %s".printf(GLib.format_size((uint64) python.received_bytes),
                                    GLib.format_size((uint64) python.download_bytes))
                : "Almost done";
            // The rest is as good as nothing.
            progress.fraction = 0.9 * python.received_bytes / python.download_bytes;
            button.label = "Cancel";
        } else if (status == "unsupported") {
            row.title = "Python";
            row.subtitle = "Holder can't install Python on this computer.";
            button.visible = false;
        } else {
            row.title = "Python isn't installed";
            row.subtitle = python.failure ?? "A free programming language. Scripts need it.";
            button.label = python.failure != null ? "Try Again" : "Install…";
            button.add_css_class("suggested-action");
        }
    }

    private void on_clicked() {
        if (state == null) {
            load();
            return;
        }
        var python = (!) state;
        if (python.status == "installing") {
            ask_daemon.begin(ScriptPythonRequest.CANCEL);
        } else if (python.status == "installed") {
            ask("Remove Python?", "Scripts can then no longer run. Your scripts and your cards stay.",
                "Keep", "Remove", Adw.ResponseAppearance.DESTRUCTIVE, ScriptPythonRequest.REMOVE);
        } else if (python.failure != null) {
            ask_daemon.begin(ScriptPythonRequest.INSTALL);
        } else {
            ask("Install Python?",
                ("Python is a free programming language. Holder uses it to run scripts.\n\n" +
                 "It is a %s download. If you use Python for other things, nothing changes there.")
                    .printf(GLib.format_size((uint64) python.download_bytes)),
                "Not Now", "Install", Adw.ResponseAppearance.SUGGESTED, ScriptPythonRequest.INSTALL);
        }
    }

    private void ask(string title, string body, string no, string yes, Adw.ResponseAppearance appearance,
                     ScriptPythonRequest request) {
        var dialog = new Adw.AlertDialog(title, body);
        dialog.add_response("no", no);
        dialog.add_response("yes", yes);
        dialog.set_response_appearance("yes", appearance);
        dialog.set_default_response(appearance == Adw.ResponseAppearance.DESTRUCTIVE ? "no" : "yes");
        dialog.set_close_response("no");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            asking = null;
            if (response == "yes") ask_daemon.begin(request);
        }));
        asking = dialog;
        dialog.present(page);
    }
}

}
