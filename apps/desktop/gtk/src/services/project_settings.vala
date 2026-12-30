namespace HolderLinux {

// What a project's people chose for it. It syncs with the project.
public interface IProjectSettingsApi : Object {
    public abstract async bool get_card_titles_in_git_history(string project_id) throws Error;
    // Returns what the project has now.
    public abstract async bool set_card_titles_in_git_history(string project_id, bool included) throws Error;
}

}
