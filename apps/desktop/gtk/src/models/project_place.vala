namespace HolderLinux {

// A page about the whole project, opened from the list under it on the left.
public class ProjectPlace : Object {
    public string id { get; construct; }
    public string title { get; construct; }
    public string icon_name { get; construct; }

    public ProjectPlace(string id, string title, string icon_name) {
        Object(id: id, title: title, icon_name: icon_name);
    }

    public static ProjectPlace[] all() {
        return {
            new ProjectPlace("flowboard", "Flowboard", "view-grid-symbolic"),
            new ProjectPlace("connections", "Connections", "network-wired-symbolic"),
            new ProjectPlace("milestones", "Milestones", "x-office-calendar-symbolic"),
            new ProjectPlace("resources", "Resources", "view-list-symbolic"),
            new ProjectPlace("scripts", "Scripts", "system-run-symbolic"),
            new ProjectPlace("history", "History", "document-open-recent-symbolic"),
            new ProjectPlace("trash", "Trash", "user-trash-symbolic")
        };
    }

    public static ProjectPlace? find(string? id) {
        foreach (var place in all()) {
            if (place.id == id) return place;
        }
        return null;
    }
}

}
