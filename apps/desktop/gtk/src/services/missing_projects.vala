namespace HolderLinux {

// One of the person's projects whose cards aren't on this device. The reasons keep the contract's names.
public class MissingProject : Object {
    public string project_id { get; construct; }
    // Empty when Home's record of it can't be read.
    public string name { get; construct; }
    public string reason { get; construct; }
    public bool can_be_opened { get; construct; }
    // What went wrong; empty when nothing did.
    public string error { get; construct; }

    // Whether the project list should mention it. One they took off this device, or whose first sync
    // simply hasn't happened yet, needs nothing from them.
    public bool needs_attention {
        get { return reason != "removed_here" && (reason != "not_fetched" || error != ""); }
    }

    public MissingProject(string project_id, string name, string reason, bool can_be_opened = false,
                          string error = "") {
        Object(project_id: project_id, name: name, reason: reason, can_be_opened: can_be_opened, error: error);
    }
}

public interface IMissingProjectsApi : Object {
    public abstract async Gee.ArrayList<MissingProject> list_missing_projects() throws Error;
    public abstract async void open_missing_project(string project_id) throws Error;
}

}
