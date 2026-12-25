namespace HolderLinux {

public delegate void RepositoryLockRemovalConfirmed(string project_id);

// Explains a project locked by Git and offers to remove the lock. Autosave keeps retrying while the
// project is locked, so only one dialog shows at a time, and turning it down keeps it away for a
// minute.
internal class RepositoryLockDialogAdapter : Object {
    private const int64 QUIET_MICROSECONDS = 60 * TimeSpan.SECOND;

    private Gtk.Window parent; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool showing = false;
    private int64 quiet_until = 0;

    public RepositoryLockDialogAdapter(Gtk.Window parent) {
        this.parent = parent;
    }

    public void offer_removal(string project_id, owned RepositoryLockRemovalConfirmed on_confirmed) {
        if (showing || get_monotonic_time() < quiet_until) {
            return;
        }
        showing = true;
        var dialog = new Adw.AlertDialog(
            DialogTextPresenter.REPOSITORY_LOCKED_TITLE,
            DialogTextPresenter.REPOSITORY_LOCKED_BODY
        );
        dialog.add_response("wait", "Not Now");
        dialog.add_response("remove", "Remove Lock and Try Again");
        dialog.set_default_response("wait");
        dialog.set_close_response("wait");
        dialog.response.connect((response) => {
            showing = false;
            if (response == "remove") {
                on_confirmed(project_id);
            } else {
                quiet_until = get_monotonic_time() + QUIET_MICROSECONDS;
            }
        });
        dialog.present(parent);
    }
}

}
