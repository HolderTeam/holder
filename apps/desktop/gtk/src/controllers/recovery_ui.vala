namespace HolderLinux {

internal class RecoveryUiController : Object, IRecoveryDialogOps {
    private RecoveryController recovery_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field declaration-only coverage artifact

    public signal void toast_requested(string message);
    public signal void error_reported(string title, string details);
    // Of the last file: most likely the password was wrong, so it can be typed again.
    public bool password_refused { get; private set; default = false; }

    public RecoveryUiController(RecoveryController recovery_controller) {
        this.recovery_controller = recovery_controller;
    }

    // Returns the path unchanged when usable, or null when it is missing or blank.
    public static string? accepted_path(string? path) {
        if (path == null || path.strip().length == 0) {
            return null;
        }
        return path;
    }

    public bool validate_pin(string pin) {
        if (RecoveryDialogPin.is_submittable(pin)) {
            return true;
        }
        toast_requested("Password is required.");
        return false;
    }

    public string? load_import_payload_from_path(string? path) {
        if (accepted_path(path) == null) {
            error_reported(
                "Couldn't open the file",
                "Please choose a local filesystem path."
            );
            return null;
        }
        try {
            return recovery_controller.load_payload_from_path(path);
        } catch (Error e) {
            error_reported("Couldn't open the file", e.message);
            return null;
        }
    }

    public async RecoveryTokenImportResult? import_payload(string pin, string recovery_token) {
        password_refused = false;
        try {
            return yield recovery_controller.import_recovery_token(pin, recovery_token);
        } catch (Error e) {
            if (e is ApiError.RECOVERY_FILE_REFUSED && ProjectFile.is_one(recovery_token) &&
                ProjectFile.needs_password(recovery_token)) {
                password_refused = true;
                return null;
            }
            error_reported("Couldn't open the file", e.message);
            return null;
        }
    }

    public string import_summary_body(RecoveryTokenImportResult result) {
        if (result.pull_status == "succeeded") {
            return "The project and its cards are on this device.";
        }
        var problem = result.remote_error != "" ? result.remote_error : result.pull_error;
        if (problem != "") {
            return "The project is on this device, but its cards couldn't be fetched yet.\n\n%s".printf(problem);
        }
        return "This device can open the project now. The file doesn't say where to fetch its cards from.";
    }
}

}
