namespace HolderLinux {

// Project Settings → Privacy: whether Git's own history of an encrypted project includes card titles. Off unless its people
// turned it on. A project that isn't encrypted always has them, so it doesn't show this.
public class CardTitlesSection : Object {
    public const string TITLE = "Include card titles in Git history";
    public const string HELP =
        "Makes Git history more readable outside Holder. The Git server can read the titles, and the names of files, " +
        "even though this project is encrypted. For changes from now on, on all its devices.";

    private IProjectSettingsApi? api;
    private Project? project;
    private uint generation = 0;
    private bool showing = false;
    private string saving = ""; // The project whose choice is on its way.

    internal Adw.SwitchRow row;
    public Adw.PreferencesPage page { get; private set; }

    public signal void error_reported(string title, string details);

    public CardTitlesSection() {
        row = new Adw.SwitchRow() { title = TITLE, subtitle = HELP };
        row.notify["active"].connect(() => { if (!showing) save.begin(); });
        var group = new Adw.PreferencesGroup();
        group.add(row);
        page = new Adw.PreferencesPage() {
            name = "privacy", title = "Privacy", icon_name = "channel-secure-symbolic", visible = false,
            description = "These are part of the project, so they're the same for everybody in it."
        };
        page.add(group);
    }

    public void set_api_client(IHolderApi? client) {
        api = client as IProjectSettingsApi;
        project = null;
        page.set_visible(false);
    }

    // Follows the project shown, which is read again as it syncs: a sync can bring another choice.
    public void set_project(Project? shown) {
        if (project == null || shown == null || ((!) project).project_id != ((!) shown).project_id)
            page.set_visible(false);
        project = shown;
        refresh.begin();
    }

    private async void refresh() {
        // What is on its way is newer than anything read now.
        if (project != null && saving == ((!) project).project_id) return;
        var current = ++generation;
        if (api == null || project == null || ((!) project).privacy_mode != "encrypted_git") {
            page.set_visible(false);
            return;
        }
        try {
            var included = yield ((!) api).get_card_titles_in_git_history(((!) project).project_id);
            if (current == generation) show(included);
        } catch (Error e) {
            // It has no settings before its first sync. The project's status says what is wrong otherwise.
            if (current == generation) page.set_visible(false);
        }
    }

    private void show(bool included) {
        showing = true;
        row.set_active(included);
        showing = false;
        row.set_sensitive(true);
        page.set_visible(true);
    }

    private async void save() {
        if (api == null || project == null) return;
        var current = ++generation;
        var wanted = row.get_active();
        var project_id = ((!) project).project_id;
        saving = project_id;
        row.set_sensitive(false);
        try {
            var included = yield ((!) api).set_card_titles_in_git_history(project_id, wanted);
            saving = "";
            if (current == generation) show(included);
            else refresh.begin(); // Another project was shown meanwhile, and perhaps this one again.
        } catch (Error e) {
            saving = "";
            if (current == generation) show(!wanted);
            else refresh.begin();
            error_reported("Couldn't change this setting", e.message);
        }
    }
}

}
