namespace HolderLinux {

// Sharing a project over GitHub. The daemon signs in and talks to GitHub; these are its answers.
// Outcomes and states keep the contract's names.

public class GitHubAccountState : Object {
    public string login { get; construct; }
    public bool needs_sign_in { get; construct; }
    public bool signed_in { get { return login != "" && !needs_sign_in; } }

    public GitHubAccountState(string login = "", bool needs_sign_in = false) {
        Object(login: login, needs_sign_in: needs_sign_in);
    }
}

public class GitHubSignInState : Object {
    public string attempt_id { get; construct; }
    public string status { get; construct; }
    public string user_code { get; construct; }
    public string verification_url { get; construct; }
    public string message { get; construct; }

    public GitHubSignInState(string attempt_id, string status, string user_code = "",
                             string verification_url = "", string message = "") {
        Object(attempt_id: attempt_id, status: status, user_code: user_code,
               verification_url: verification_url, message: message);
    }
}

public class GitHubProjectSharing : Object {
    // Empty when the project isn't on GitHub.
    public string repository { get; construct; }
    // Empty when nobody is signed in.
    public string access { get; construct; }
    public bool automatic_approval { get; construct; }
    public bool can_manage { get { return repository != "" && access == "admin"; } }

    public GitHubProjectSharing(string repository = "", string access = "", bool automatic_approval = false) {
        Object(repository: repository, access: access, automatic_approval: automatic_approval);
    }
}

public class GitHubContributor : Object {
    public int64 account_id { get; construct; }
    public string login { get; construct; }
    public bool owner { get; construct; }

    public GitHubContributor(int64 account_id, string login, bool owner = false) {
        Object(account_id: account_id, login: login, owner: owner);
    }
}

public class GitHubInvitation : Object {
    public int64 invitation_id { get; construct; }
    public string login { get; construct; }
    public bool expired { get; construct; }

    public GitHubInvitation(int64 invitation_id, string login, bool expired = false) {
        Object(invitation_id: invitation_id, login: login, expired: expired);
    }
}

// A device that can still sync although its person can't push any more.
public class GitHubLeftoverDevice : Object {
    public int64 deploy_key_id { get; construct; }
    public string login { get; construct; }
    public string device_name { get; construct; }

    public GitHubLeftoverDevice(int64 deploy_key_id, string login = "", string device_name = "") {
        Object(deploy_key_id: deploy_key_id, login: login, device_name: device_name);
    }
}

// A device Holder added to the repository. What GitHub says of its key is used over the project's own
// record, which any contributor can change.
public class GitHubDevice : Object {
    public int64 deploy_key_id { get; construct; }
    // The key's title on GitHub. Empty when it is gone, so only the project still lists the device.
    public string title { get; construct; }
    public string key_fingerprint { get; construct; }
    public string login { get; construct; }
    public string device_name { get; construct; }
    public int64 added_at { get; construct; }
    public bool can_sync {
        get { return title != ""; }
    }

    public GitHubDevice(int64 deploy_key_id, string title, string key_fingerprint = "", string login = "",
                        string device_name = "", int64 added_at = 0) {
        Object(deploy_key_id: deploy_key_id, title: title, key_fingerprint: key_fingerprint, login: login,
               device_name: device_name, added_at: added_at);
    }
}

public class GitHubDeviceList : Object {
    public Gee.ArrayList<GitHubDevice> devices = new Gee.ArrayList<GitHubDevice>();
    // Whether the project's own list couldn't be read, so one that only it names may be missing.
    public bool records_unread = false;
}

public class GitHubContributorList : Object {
    public Gee.ArrayList<GitHubContributor> members = new Gee.ArrayList<GitHubContributor>();
    public Gee.ArrayList<GitHubInvitation> invitations = new Gee.ArrayList<GitHubInvitation>();
    public Gee.ArrayList<GitHubLeftoverDevice> leftover = new Gee.ArrayList<GitHubLeftoverDevice>();
}

public class GitHubRemovalResult : Object {
    public string outcome { get; construct; }
    public bool account_gone { get; construct; }
    public int devices_removed { get; construct; }
    public int devices_left { get; construct; }
    // Whether every one of their devices could be looked for.
    public bool devices_checked { get; construct; }

    public GitHubRemovalResult(string outcome, bool account_gone = false, int devices_removed = 0,
                               int devices_left = 0, bool devices_checked = true) {
        Object(outcome: outcome, account_gone: account_gone, devices_removed: devices_removed,
               devices_left: devices_left, devices_checked: devices_checked);
    }
}

public class GitHubDeviceRequest : Object {
    public string project_id { get; construct; }
    public string repository { get; construct; }
    public int issue_number { get; construct; }
    public int64 author_id { get; construct; }
    public string author_login { get; construct; }
    public string device_name { get; construct; }
    public string key_fingerprint { get; construct; }
    public bool has_access { get; construct; }
    // The request exactly as the daemon gave it, sent back so that it only acts on what the
    // owner was shown. Null when it couldn't be read, so it can only be declined.
    public Json.Node? request { get; construct; }

    public GitHubDeviceRequest(string project_id, string repository, int issue_number,
                               int64 author_id, string author_login, string device_name,
                               string key_fingerprint, bool has_access, Json.Node? request) {
        Object(project_id: project_id, repository: repository, issue_number: issue_number,
               author_id: author_id, author_login: author_login, device_name: device_name,
               key_fingerprint: key_fingerprint, has_access: has_access, request: request);
    }
}

// A device the daemon removed because its person can't push any more.
public class GitHubRemovedDevice : Object {
    public string project_id { get; construct; }
    public string login { get; construct; }
    public string device_name { get; construct; }
    public int64 removed_at { get; construct; }

    public GitHubRemovedDevice(string project_id, string login, string device_name, int64 removed_at) {
        Object(project_id: project_id, login: login, device_name: device_name, removed_at: removed_at);
    }
}

public class GitHubDeviceRequests : Object {
    public Gee.ArrayList<GitHubRemovedDevice> removed = new Gee.ArrayList<GitHubRemovedDevice>();
    public Gee.ArrayList<GitHubDeviceRequest> pending = new Gee.ArrayList<GitHubDeviceRequest>();
    // Why the latest check couldn't finish; empty when it did.
    public string problem = "";
    // Projects whose repository GitHub doesn't show this account.
    public Gee.HashSet<string> hidden_projects = new Gee.HashSet<string>();
}

public class GitHubApprovalResult : Object {
    public string outcome { get; construct; }
    public string decision { get; construct; }
    public string login { get; construct; }
    public string message { get; construct; }

    public GitHubApprovalResult(string outcome, string decision = "approve", string login = "",
                                string message = "") {
        Object(outcome: outcome, decision: decision, login: login, message: message);
    }
}

// A device request that was sent by hand, as the daemon read it.
public class GitHubSentRequest : Object {
    public string device_name { get; construct; }
    public string key_fingerprint { get; construct; }
    public Json.Node request { get; construct; }

    public GitHubSentRequest(string device_name, string key_fingerprint, Json.Node request) {
        Object(device_name: device_name, key_fingerprint: key_fingerprint, request: request);
    }
}

// This device's own request to join a project's repository.
public class GitHubDeviceAccess : Object {
    public string status { get; construct; }
    public int issue_number { get; construct; }
    // Empty when this device has made no key for the repository.
    public string key_fingerprint { get; construct; }

    public GitHubDeviceAccess(string status, int issue_number = 0, string key_fingerprint = "") {
        Object(status: status, issue_number: issue_number, key_fingerprint: key_fingerprint);
    }
}

public class GitHubInvitationResult : Object {
    public string outcome { get; construct; }
    // The invitation waiting for them, for the project's file; 0 for none.
    public int64 invitation_id { get; construct; }

    public GitHubInvitationResult(string outcome, int64 invitation_id = 0) {
        Object(outcome: outcome, invitation_id: invitation_id);
    }
}

// What giving a project its own repository did.
public class GitHubSetupResult : Object {
    public string outcome { get; construct; }
    public string repository { get; construct; }
    // Where on GitHub to put right what's in the way; empty when nothing is.
    public string url { get; construct; }

    public GitHubSetupResult(string outcome, string repository = "", string url = "") {
        Object(outcome: outcome, repository: repository, url: url);
    }
}

public interface IGitHubSharingApi : Object {
    public abstract async GitHubAccountState get_github_account() throws Error;
    public abstract async void sign_out_of_github() throws Error;
    public abstract async GitHubSignInState start_github_sign_in() throws Error;
    public abstract async GitHubSignInState get_github_sign_in(string attempt_id) throws Error;
    public abstract async GitHubSignInState cancel_github_sign_in(string attempt_id) throws Error;
    public abstract async GitHubProjectSharing get_github_sharing(string project_id) throws Error;
    public abstract async void set_github_automatic_approval(string project_id, bool enabled) throws Error;
    public abstract async GitHubContributorList list_github_contributors(string project_id) throws Error;
    public abstract async GitHubInvitationResult invite_github_contributor(string project_id,
                                                                           string login) throws Error;
    // Makes a private repository for a project that has none, and sets it as its remote.
    public abstract async GitHubSetupResult set_up_github_repository(string project_id) throws Error;
    // The project's file, naming the invitation of whoever it's for.
    public abstract async string write_github_share_file(string project_id, string pin,
                                                         int64 invitation_id) throws Error;
    // Accepts this account's invitation to a project, which the file it came in names.
    public abstract async string join_github_project(string project_id, string file) throws Error;
    public abstract async string cancel_github_invitation(string project_id,
                                                          GitHubInvitation invitation) throws Error;
    public abstract async GitHubRemovalResult remove_github_contributor(string project_id,
                                                                        int64 account_id) throws Error;
    // Kept if its person can push again since the list was read.
    public abstract async string remove_github_leftover_device(string project_id,
                                                               int64 deploy_key_id) throws Error;
    public abstract async GitHubDeviceList list_github_devices(string project_id) throws Error;
    public abstract async string remove_github_device(string project_id, int64 deploy_key_id) throws Error;
    // As last checked, for every project the account manages. Asks GitHub nothing.
    public abstract async GitHubDeviceRequests get_github_device_requests() throws Error;
    // Asks GitHub now, for every project the account manages.
    public abstract async GitHubDeviceRequests check_github_device_requests() throws Error;
    public abstract async GitHubApprovalResult approve_github_device_request(
        GitHubDeviceRequest request) throws Error;
    public abstract async string decline_github_device_request(GitHubDeviceRequest request) throws Error;
    public abstract async GitHubSentRequest read_github_sent_request(string project_id, string text) throws Error;
    // For the account with this ID, or 0 for nobody on GitHub.
    public abstract async GitHubApprovalResult add_github_sent_device(string project_id, GitHubSentRequest request,
                                                                      int64 account_id) throws Error;
    public abstract async GitHubDeviceAccess get_github_device_access(string project_id) throws Error;
    public abstract async GitHubDeviceAccess request_github_device_access(string project_id) throws Error;
    // The same request as text, to send by hand. Needs no sign-in.
    public abstract async string get_github_device_access_text(string project_id) throws Error;
}

}
