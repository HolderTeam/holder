namespace HolderLinux {

// What Desktop says about sharing over GitHub. The words match Holder on Android, so that someone
// following instructions from a person on the other finds the same things.
public class GitHubSharingText : Object {
    public const string NO_REMOTE =
        "This project is only on this device. Share it to work on it with someone.";
    public const string HOME_IS_PRIVATE =
        "Home is private to you, so it can't be shared. To share cards, make a project for them.";
    private const string ANOTHER_HOST = "To use another Git host, set the project up in Git Sync first.";

    // For a project that has no repository yet.
    public static string share_first_time(bool signed_in, bool encrypted) {
        var privacy = encrypted
            ? "GitHub can see the project's name, but not what's in it." : "This project isn't encrypted, so GitHub can read it.";
        return (signed_in
            ? "Type the GitHub username of the person to share this project with. Holder keeps a private copy on your " +
              "GitHub account, which only the people you invite can open. %s"
            : "Share this project through GitHub: sign in, and Holder keeps a private copy on your account, which " +
              "only the people you invite can open. %s").printf(privacy) + "\n" + ANOTHER_HOST;
    }

    // What someone has to do on GitHub before a repository can be used.
    public static string setup_needed(GitHubSetupResult result) {
        if (result.outcome == "repository_public") {
            return "%s is public, so anyone could see this project. Make it private in its settings on GitHub."
                .printf(result.repository);
        }
        return result.repository == ""
            ? "GitHub needs you to allow Holder on your account, once. Open GitHub and choose which repositories it may " +
              "use, then Install. Holder carries on by itself.\n" +
              "All repositories is simplest if this account is new. To keep Holder away from others you have, choose " +
              "Only select repositories and pick any one: Holder adds those it makes."
            : ("Holder isn't allowed to use %s yet. Open GitHub, add it to the selected repositories, then Save. " +
              "Holder carries on by itself.").printf(result.repository);
    }

    // Who can invite, and what someone who can't is still able to do.
    public static string share_explanation(GitHubProjectSharing sharing) {
        if (sharing.repository == "") {
            return "Send this project to someone who can already reach its repository. They open the file in Holder.";
        }
        switch (sharing.access) {
        case "admin":
            return "Invite a contributor by GitHub username. Contributors can read, write and delete cards and " +
                "other project data. Only you can invite or remove contributors.";
        case "":
            return "Sign in to GitHub to invite someone from Holder. You can still send this project to someone " +
                "who can already push to it.";
        case "not_visible":
            return ("GitHub doesn't show %s to this account. If it's yours, install Holder's GitHub App on it. " +
                "You can still send this project to someone who can already push to it.").printf(sharing.repository);
        case "unknown":
            return "Couldn't check what this account can do with %s. You can still send this project to someone who can already push to it."
                .printf(sharing.repository);
        default:
            return "Only the repository's owner can invite someone. You can send this project to someone who can already push to it.";
        }
    }

    public static string contributors_explanation(GitHubProjectSharing sharing) {
        if (sharing.repository == "") {
            return "This project isn't on GitHub, so its contributors are managed where it's hosted.";
        }
        switch (sharing.access) {
        case "admin":
            return "";
        case "":
            return "Sign in to GitHub to see who can work on this project.";
        case "not_visible":
            return "GitHub doesn't show %s to this account. If it's yours, install Holder's GitHub App on it."
                .printf(sharing.repository);
        case "unknown":
            return "Couldn't check what this account can do with %s. Try again.".printf(sharing.repository);
        default:
            return "Only the owner of %s can manage its contributors.".printf(sharing.repository);
        }
    }

    public static bool can_push(string access) {
        return access == "admin" || access == "write";
    }

    // Why GitHub refuses to sync a project, and what to do about it.
    public static string refused(string repository, string access) {
        var owner = repository.split("/")[0];
        switch (access) {
        case "admin":
        case "write":
            return ("This account can change %s, but GitHub still refuses it. Check that Holder is allowed to use " +
                "the repository, or try again in a moment.").printf(repository);
        case "read":
            return "This account can only read %s. Ask %s to invite you.".printf(repository, owner);
        case "not_visible":
            return ("This account can't open %s. Ask %s to invite you, or sign in as the account they invited. " +
                "What's already on this device stays here.").printf(repository, owner);
        case "":
        case "signed_out":
            return "Sign in as someone who can open %s, and Holder does the rest.".printf(repository);
        default:
            return "Couldn't check what this account can do with %s. Try again.".printf(repository);
        }
    }

    // What inviting did. Empty for an account that doesn't exist, as nothing was done.
    public static string invited(string login, string outcome) {
        switch (outcome) {
        case "invited":
            return "Invited %s.".printf(login);
        case "already_invited":
            return "%s already has an invitation.".printf(login);
        case "already_contributor":
            return "%s can already push.".printf(login);
        case "granted_push":
            return "%s can now push.".printf(login);
        default:
            return "";
        }
    }

    // Whether an answer to joining a project means its cards can be fetched.
    public static bool has_joined(string outcome) {
        return outcome == "joined" || outcome == "already_in" || outcome == "read_only";
    }

    // Why someone couldn't join, and what to do about it.
    public static string not_joined(string login, string outcome) {
        if (outcome == "invitation_expired") {
            return "The invitation has run out. Ask whoever sent you the file to invite %s again.".printf(login);
        }
        return ("%s hasn't been invited to this project. Ask whoever sent you the file to invite %s, " +
            "or sign in as the account they invited.").printf(login, login);
    }

    // Whether the person has an invitation to accept before they can sync.
    public static bool has_to_accept(string outcome) {
        return outcome == "invited" || outcome == "already_invited";
    }

    // What to send with the project's file: the recipient's steps, in order. The file takes care of
    // the invitation, unless it couldn't name it: then the repository is given to accept it there.
    public static string share_message(string project_name, string invitation_repository, bool encrypted) {
        var open_file = "Open the attached file in Holder. On a computer, that's Open Shared Project… in the ☰ menu." +
            (encrypted ? " I'll send you its password separately." : "");
        var steps = invitation_repository == ""
            ? open_file
            : "1. Accept the invitation: https://github.com/%s/invitations\n2. %s"
                .printf(invitation_repository, open_file);
        return "I've shared my Holder project \"%s\" with you.\n%s".printf(project_name, steps);
    }

    // A project's name as a file's, without what some systems don't allow there.
    public static string share_filename(string project_name) {
        var name = new StringBuilder();
        unichar c;
        int i = 0;
        while (project_name.get_next_char(ref i, out c)) {
            name.append_unichar(c < 0x20 || "/\\:*?\"<>|".index_of_char(c) >= 0 ? '-' : c);
        }
        var safe = name.str.strip();
        while (safe.has_prefix(".")) {
            safe = safe.substring(1).strip();
        }
        return (safe == "" ? "project" : safe) + ".holder";
    }

    // A username as typed or pasted, without an @ or a link before it; null when GitHub has none like it.
    public static string? login_name(string typed) {
        var name = typed.strip();
        foreach (var prefix in new string[] { "https://", "http://", "www.", "github.com/", "@" }) {
            if (name.down().has_prefix(prefix)) {
                name = name.substring(prefix.length);
            }
        }
        if (name.has_suffix("/")) {
            name = name.substring(0, name.length - 1);
        }
        return Regex.match_simple("^[A-Za-z0-9][A-Za-z0-9-]{0,38}$", name) ? name : null;
    }

    public static string cancelled(string login, string outcome) {
        switch (outcome) {
        case "cancelled":
            return "Cancelled %s's invitation.".printf(login);
        case "accepted_first":
            return "%s had already accepted, so they're now a contributor. Remove them if you meant to.".printf(login);
        case "still_there":
            return "%s's invitation is still open. Try again.".printf(login);
        default:
            return "Couldn't check with GitHub that %s's invitation was cancelled. Check the list again.".printf(login);
        }
    }

    public static string removed(string login, GitHubRemovalResult result) {
        switch (result.outcome) {
        case "removed":
            break;
        case "is_owner":
            return "%s owns the repository, so can't be removed.".printf(login);
        case "is_yourself":
            return "You can't remove yourself here.";
        case "still_there":
            return "%s is still a contributor. Try again.".printf(login);
        case "access_elsewhere":
            return ("Removed %s as a collaborator, but they still have access through an organization, so their " +
                "devices were left as they are.").printf(login);
        default:
            return "Couldn't check with GitHub that %s was removed. Check the list again.".printf(login);
        }
        var lead = result.account_gone
            ? "%s's GitHub account no longer exists".printf(login) : "Removed %s".printf(login);
        if (result.devices_left > 0) {
            return "%s, but %s of theirs can still sync. Remove them again below.".printf(
                lead, devices(result.devices_left));
        }
        if (!result.devices_checked) {
            return "%s, but couldn't check all of their devices. Check the list again.".printf(lead);
        }
        if (result.devices_removed == 0) {
            return lead + ".";
        }
        return result.account_gone
            ? "%s. Removed their %s.".printf(lead, devices(result.devices_removed))
            : "%s and their %s.".printf(lead, devices(result.devices_removed));
    }

    public static string still_syncing(GitHubLeftoverPerson person) {
        return "No longer a contributor, but %s can still sync".printf(devices(person.devices));
    }

    private static string devices(int count) {
        return count == 1 ? "1 device" : "%d devices".printf(count);
    }
}

}
