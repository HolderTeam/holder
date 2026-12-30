namespace HolderLinux {

// One project's settings. See docs/settings.md for where a new one goes.
public class ProjectSettingsDialog : SettingsDialog {
    internal SharingSettings sharing { get; private set; }

    // For what is said after this was closed.
    public signal void toast_requested(string message);

    public ProjectSettingsDialog(Project project, SharingSettings sharing) {
        base(project.label);
        this.sharing = sharing;
        add_category(sharing.page, SharingSettings.summary(project));
        // In a narrow window, the list would hide the only page there is.
        show_category(sharing.page.name);
        sharing.said.connect(say);
        sharing.refresh.begin();
    }

    private void say(string message) {
        if (get_mapped()) show_message(message);
        else toast_requested(message);
    }
}

}
