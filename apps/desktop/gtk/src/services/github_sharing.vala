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
    public bool can_manage { get { return repository != "" && access == "admin"; } }

    public GitHubProjectSharing(string repository = "", string access = "") {
        Object(repository: repository, access: access);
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

// Someone who can't push any more, though devices of theirs can still sync: Holder on Android gives
// each device a key of its own.
public class GitHubLeftoverPerson : Object {
    public int64 account_id { get; construct; }
    public string login { get; construct; }
    public int devices { get; set; default = 1; }

    public GitHubLeftoverPerson(int64 account_id, string login = "") {
        Object(account_id: account_id, login: login);
    }
}

public class GitHubContributorList : Object {
    public Gee.ArrayList<GitHubContributor> members = new Gee.ArrayList<GitHubContributor>();
    public Gee.ArrayList<GitHubInvitation> invitations = new Gee.ArrayList<GitHubInvitation>();
    public Gee.ArrayList<GitHubLeftoverPerson> leftover = new Gee.ArrayList<GitHubLeftoverPerson>();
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
}

}
