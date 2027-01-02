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
    // With [removed], those the person removed from their list instead.
    public abstract async Gee.ArrayList<MissingProject> list_missing_projects(bool removed = false) throws Error;
    // Removes one from the person's list on all their devices. Opening it brings it back.
    public abstract async void remove_missing_project(string project_id) throws Error;
    public abstract async void open_missing_project(string project_id) throws Error;
    // Makes the Home its person already has this device's Home too, with what this device's own
    // holds. ApiError.CONFLICT when that can't be moved.
    public abstract async void use_project_as_home(string project_id) throws Error;
    public abstract async void remove_project_from_device(string project_id) throws Error;
}

// What the code says of Home, for the person to compare on both screens.
public class HomeToCompare : Object {
    public string server { get; construct; }
    // Whose it is on GitHub; empty for another server.
    public string account { get; construct; }
    public string computer { get; construct; }
    public string home_code { get; construct; }

    public HomeToCompare(string server, string account, string computer, string home_code) {
        Object(server: server, account: account, computer: computer, home_code: home_code);
    }
}

// How adding a device to this one's Home stands. The statuses keep the contract's names.
public class HomeInvitationState : Object {
    public string invitation_id { get; construct; }
    public string status { get; construct; }
    // What the QR code says; empty when there is none to scan.
    public string code { get; construct; }
    // What the device that asked calls itself, which can be anything.
    public string device_name { get; construct; }
    public bool wrong_number { get; construct; }
    public string message { get; construct; }
    // Null before there is a code.
    public HomeToCompare? home { get; construct; }

    public HomeInvitationState(string invitation_id, string status, string code = "", string device_name = "",
                               bool wrong_number = false, string message = "", HomeToCompare? home = null) {
        Object(invitation_id: invitation_id, status: status, code: code, device_name: device_name,
               wrong_number: wrong_number, message: message, home: home);
    }
}

public interface IHomeInvitationApi : Object {
    public abstract async HomeInvitationState start_home_invitation() throws Error;
    public abstract async HomeInvitationState get_home_invitation(string invitation_id) throws Error;
    public abstract async HomeInvitationState type_home_invitation_number(string invitation_id,
                                                                          string number) throws Error;
    public abstract async HomeInvitationState cancel_home_invitation(string invitation_id) throws Error;
}

// A device that uses the person's Home.
public class HomeDevice : Object {
    public string device_id { get; construct; }
    // What it calls itself, which can be anything.
    public string name { get; construct; }
    public int64 added_at { get; construct; }
    public bool has_joined { get; construct; }
    // The fingerprint of its own SSH key; empty when it hasn't said.
    public string ssh_key { get; construct; }
    public bool this_device { get; construct; }

    public HomeDevice(string device_id, string name, int64 added_at, bool has_joined = true, string ssh_key = "",
                      bool this_device = false) {
        Object(device_id: device_id, name: name, added_at: added_at, has_joined: has_joined, ssh_key: ssh_key,
               this_device: this_device);
    }

    public bool same_as(HomeDevice other) {
        return device_id == other.device_id && name == other.name && added_at == other.added_at &&
               has_joined == other.has_joined && ssh_key == other.ssh_key && this_device == other.this_device;
    }
}

public interface IHomeDevicesApi : Object {
    public abstract async Gee.ArrayList<HomeDevice> list_home_devices() throws Error;
    // Both return the list as it is then.
    public abstract async Gee.ArrayList<HomeDevice> remove_home_device(string device_id) throws Error;
    public abstract async Gee.ArrayList<HomeDevice> restore_home_device(string device_id) throws Error;
}

// "I already use Holder": bringing the Home a person already has to a new device.
public class UseMyHomeText : Object {
    public const string TITLE = "Import My Existing Data";
    public const string HELP =
        "On your other device, make sure Home syncs. Then open Preferences there, choose Sync and save a " +
        "recovery file. Bring that file here and choose it.\n\nOnly use one you made yourself: it becomes this " +
        "device's Home, and anything you've written in the Home here moves into it.";
    public const string DONE = "Your Home is here. Your other projects are on their way.";
    // Core says why, and names the file when one is in the way.
    public static string not_merged(string reason) {
        var why = reason.has_prefix("conflict: ") ? reason.substring("conflict: ".length) : reason;
        return "Holder couldn't merge this device's own Home into that one, so nothing was changed.\n\nThe reason: %s."
            .printf(why);
    }

    public static string not_yet(string reason) {
        return "%s\n\nChoose the file again to try once more.".printf(reason);
    }

    public const string DOESNT_SYNC =
        "Nothing was imported, because that file is for a project that doesn't sync yet. On your other device, set up " +
        "syncing for Home, then save a new recovery file and choose that one here.";

    // Beside the projects it is offered only while nothing was made here. Preferences always has it.
    // One card is the welcome card; none may only mean they haven't loaded yet.
    public static bool offered(ListModel projects, uint home_cards) {
        if (projects.get_n_items() != 1 || home_cards != 1) return false;
        var only = projects.get_item(0) as Project;
        return only != null && ((!) only).is_home && ((!) only).is_only_here;
    }
}

}
