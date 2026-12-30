namespace HolderLinux {

public delegate void RecoveryPinAccepted(string pin);
public delegate void RecoveryImportReady(string pin, string recovery_token);
// The path is null when the chosen location is not a local file; the receiver reports that.
public delegate void RecoverySavePathReady(string? path);

internal class RecoveryDialogAdapter : Object {
    private Gtk.Window parent;
    private IRecoveryDialogOps recovery_ui_ops;
    private IFilePicker file_picker;

    public signal void error_reported(string title, string details);

    public RecoveryDialogAdapter(Gtk.Window parent,
                                 IRecoveryDialogOps recovery_ui_ops,
                                 IFilePicker? file_picker = null) {
        this.parent = parent;
        this.recovery_ui_ops = recovery_ui_ops;
        this.file_picker = file_picker ?? new GtkFilePicker();
    }

    // note, when given, is advice shown in small text under the password field.
    public void request_pin(string title,
                            string body,
                            owned RecoveryPinAccepted on_pin,
                            string? note = null) {
        var dialog = new Adw.AlertDialog(title, body);
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("continue", "Continue");
        dialog.set_response_appearance("continue", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("continue");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);

        var pin_entry = new Gtk.Entry();
        pin_entry.set_placeholder_text("Password");
        pin_entry.set_input_purpose(Gtk.InputPurpose.PASSWORD);
        pin_entry.set_visibility(false);
        pin_entry.set_activates_default(true);

        var content = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        var pin_label = new Gtk.Label("Password") { xalign = 0.0f };
        content.append(pin_label);
        content.append(pin_entry);
        if (note != null) {
            var note_label = new Gtk.Label((!) note) { xalign = 0.0f, wrap = true };
            note_label.add_css_class("caption");
            note_label.add_css_class("dim-label");
            content.append(note_label);
        }
        dialog.set_extra_child(content);
        dialog.set_response_enabled("continue", false);
        handlers.add(pin_entry, pin_entry.changed.connect(() => {
            dialog.set_response_enabled("continue", RecoveryDialogPin.is_submittable(pin_entry.get_text()));
        }));

        handlers.add(dialog, dialog.response.connect((response) => {
            if (response != "continue") {
                return;
            }
            var pin = RecoveryDialogPin.normalize(pin_entry.get_text());
            if (!recovery_ui_ops.validate_pin(pin)) {
                return;
            }
            on_pin(pin);
        }));
        dialog.present(parent);
    }

    public void open_import_dialog(owned RecoveryImportReady on_import_ready) {
        choose_import_file.begin((owned) on_import_ready);
    }

    private async void choose_import_file(owned RecoveryImportReady on_import_ready) {
        try {
            var file = yield file_picker.pick_file(parent, "Open Project File", false);
            if (file == null) {
                return;
            }
            var recovery_token = recovery_ui_ops.load_import_payload_from_path(file.get_path());
            if (recovery_token == null) {
                return;
            }
            if (!ProjectFile.needs_password((!) recovery_token)) {
                on_import_ready("", recovery_token);
                return;
            }
            request_pin(
                "Enter the Password",
                "This file is locked with a password. If someone sent it to you, they have the password too.",
                (pin) => {
                    on_import_ready(pin, recovery_token);
                }
            );
        } catch (IOError.CANCELLED e) {
            // User cancelled.
        } catch (Error e) {
            error_reported("Couldn't open the file", e.message);
        }
    }

    public void open_save_dialog(string default_filename, owned RecoverySavePathReady on_save_path_ready) {
        choose_save_file.begin(default_filename, (owned) on_save_path_ready);
    }

    private async void choose_save_file(string default_filename,
                                        owned RecoverySavePathReady on_save_path_ready) {
        try {
            var file = yield file_picker.save_file(parent, "Save Recovery File", default_filename);
            if (file == null) {
                return;
            }
            // A location that is not a local file has no path; the receiver tells the user so, the
            // same way importing does, instead of the choice silently doing nothing.
            on_save_path_ready(file.get_path());
        } catch (IOError.CANCELLED e) {
            // User cancelled.
        } catch (Error e) {
            error_reported("Couldn't save the recovery file", e.message);
        }
    }

    public void show_import_summary(RecoveryTokenImportResult result) {
        var dialog = new Adw.AlertDialog(
            "Project Opened",
            recovery_ui_ops.import_summary_body(result)
        );
        dialog.add_response("ok", "OK");
        dialog.set_default_response("ok");
        dialog.set_close_response("ok");
        dialog.present(parent);
    }
}

}
