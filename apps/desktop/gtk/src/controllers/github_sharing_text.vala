namespace HolderLinux {

// What Desktop says about sharing over GitHub. The words match Holder on Android, so that someone
// following instructions from a person on the other finds the same things.
public class GitHubSharingText : Object {
    public const string NO_REMOTE =
        "This project is only on this device. Share it to work on it with someone.";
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
            ? "GitHub needs you to allow Holder on your account, once. Open GitHub, choose All repositories, then Install. " +
              "Holder carries on by itself."
            : ("Holder isn't allowed to use %s yet. Open GitHub, choose All repositories, then Save. " +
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

    // For a device that could sync and is refused now.
    private static string device_removed_from(string repository, string permission) {
        var owner = repository.split("/")[0];
        var kept = "What's already on this device stays here.";
        switch (permission) {
        case "admin":
            return "This device was removed from %s, so it can't sync any more. %s It's your repository, so you can ask here and add it again from Contributors."
                .printf(repository, kept);
        case "write":
            return "This device was removed from %s, so it can't sync any more. %s You can still push there, so you can ask %s to add it again."
                .printf(repository, kept, owner);
        case "read":
        case "not_visible":
            return "This device was removed from %s, as this account can't push there any more. %s If you should still have access, ask %s to invite you again."
                .printf(repository, kept, owner);
        case "":
            return "This device was removed from %s, so it can't sync any more. %s Sign in to GitHub to see whether you can ask %s to add it again."
                .printf(repository, kept, owner);
        default:
            return "This device was removed from %s, so it can't sync any more. %s Couldn't check what this account can do there. Try again."
                .printf(repository, kept);
        }
    }

    // How this device's request to join the repository stands, and what to do next.
    public static string device_access(string repository, GitHubDeviceAccess? access, string permission) {
        var owner = repository.split("/")[0];
        switch (access != null ? ((!) access).status : "") {
        case "waiting":
            return "This device's request (#%d) is waiting for %s to add it.".printf(((!) access).issue_number, owner);
        case "added":
            return "Request #%d was closed, but GitHub still refuses this device, so it wasn't added."
                .printf(((!) access).issue_number);
        case "declined":
            return "%s declined this device's request.".printf(owner);
        case "accepted":
            return device_removed_from(repository, permission);
        }
        switch (permission) {
        case "admin":
            return "This repository is yours. Ask here, then add this device from Contributors, on any of your devices.";
        case "write":
            return "You can push to %s, but only %s can add devices. Ask them here, and this device syncs once they add it."
                .printf(repository, owner);
        case "read":
            return "This account can only read %s. Ask %s to let you push to it.".printf(repository, owner);
        case "not_visible":
            return ("If %s invited you to the repository, accept the invitation on GitHub, then come back here. " +
                "They also need Holder's GitHub App on it.").printf(owner);
        case "":
            return "GitHub refused this device. Sign in to GitHub to ask %s to add it.".printf(owner);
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
        var open_file = "Open the attached file in Holder." +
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
            return "%s, but %s of theirs can still sync. Remove %s below.".printf(
                lead, devices(result.devices_left), result.devices_left == 1 ? "it" : "them");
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

    public static string device_label(string device_name) {
        return device_name != "" ? device_name : "a device";
    }

    // What to call a device: its name, or else what GitHub calls its key.
    public static string device_title(GitHubDevice device) {
        if (device.device_name != "") return device.device_name;
        return device.title != "" && device.login == "" ? device.title : "A device";
    }

    public static string device_details(GitHubDevice device) {
        string[] parts = {};
        if (device.login != "") parts += device.login;
        if (device.added_at > 0) {
            parts += "added %s".printf(new DateTime.from_unix_local(device.added_at).format("%x"));
        }
        if (!device.can_sync) parts += "can't sync; only this project still lists it";
        return string.joinv(" · ", parts);
    }

    // Shows the key as GitHub has it, so that a changed name can't get another device removed.
    public static string remove_device_question(GitHubDevice device) {
        if (!device.can_sync) {
            return "Its key is no longer on GitHub, so it can't sync. This removes it from the project's list.";
        }
        var key = device.key_fingerprint != ""
            ? "%s\n%s".printf(device.title, device.key_fingerprint) : device.title;
        return ("The device with this key will no longer be able to sync this project. " +
            "Any data already downloaded will remain on it.\n\n%s").printf(key);
    }

    public static string device_removed(string device_name, string outcome) {
        var name = device_name != "" ? device_name : "the device";
        switch (outcome) {
        case "removed":
        case "gone":
            return "Removed %s.".printf(name);
        case "not_forgotten":
            return "Removed %s, but this project still lists it.".printf(name);
        case "kept":
            return "Kept %s: its owner can push to the repository again.".printf(name);
        default:
            return "Couldn't remove %s. Try again.".printf(name);
        }
    }

    public static string asks(GitHubDeviceRequest request) {
        return request.request == null
            ? "%s's request #%d can't be read.".printf(request.author_login, request.issue_number)
            : "%s asks to add %s.".printf(request.author_login, device_label(request.device_name));
    }

    public static string lost_access(GitHubRemovedDevice device, string project_name) {
        var who = device.login != "" ? device.login : "its owner";
        return "Removed %s from %s, as %s can't push to it any more.".printf(
            device_label(device.device_name), project_name != "" ? project_name : "a project", who);
    }

    // Tells the owner about requests that have just come in, wherever they are in the app.
    public static string arrived(Gee.ArrayList<GitHubDeviceRequest> requests, string project_name) {
        if (requests.size == 1) {
            var where = project_name != "" ? " (%s)".printf(project_name) : "";
            return "%s%s Answer in Contributors.".printf(asks(requests[0]), where);
        }
        return "%d devices are waiting to be added. Answer in Contributors.".printf(requests.size);
    }

    public static string approved(GitHubDeviceRequest request, GitHubApprovalResult result) {
        var device = device_label(request.device_name);
        var login = result.login != "" ? result.login : request.author_login;
        switch (result.outcome) {
        case "added":
            return "Added %s for %s. It can sync now.".printf(device, login);
        case "added_not_recorded":
            return ("Added %s for %s, but couldn't record it in this project, so Holder can't remove it later. " +
                "Add it again to retry.").printf(device, login);
        case "added_not_closed":
            return "Added %s for %s, but couldn't close the request on GitHub. Add it again to retry."
                .printf(device, login);
        case "key_conflict":
            return "%s's key is already on the repository, but read-only or for someone else, so it wasn't added."
                .printf(device);
        }
        switch (result.decision) {
        case "not_allowed":
            return "%s can't push to %s, so %s wasn't added.".printf(login, request.repository, device);
        case "unreadable":
            return "That request isn't for %s.".printf(request.repository);
        case "edited":
            return "That request was edited after it was filed, so %s wasn't added.".printf(device);
        case "changed":
            return "That request was closed or changed on GitHub since it was shown, so %s wasn't added.".printf(device);
        default:
            return "Couldn't check that request with GitHub, so %s wasn't added. Try again.".printf(device);
        }
    }

    public static string sent_added(string device_name, GitHubApprovalResult result) {
        var device = device_label(device_name);
        switch (result.outcome) {
        case "added":
            return "Added %s. It can sync now.".printf(device);
        case "added_not_recorded":
            return "Added %s, but couldn't record it in this project. Add it again to retry.".printf(device);
        case "key_conflict":
            return "%s's key is already on the repository, but read-only or for someone else, so it wasn't added."
                .printf(device);
        }
        switch (result.decision) {
        case "not_allowed":
            return "%s can't push to this repository, so %s wasn't added.".printf(
                result.login != "" ? result.login : "That person", device);
        case "unreadable":
            return "That request is for another repository.";
        default:
            return "Couldn't add %s. Try again.".printf(device);
        }
    }

    public static string declined(GitHubDeviceRequest request, string outcome) {
        var device = device_label(request.device_name);
        switch (outcome) {
        case "declined":
            return "Declined %s.".printf(device);
        case "not_open":
            return "That request was already dealt with.";
        case "has_access":
            return "%s can already sync, so its request can't be declined.".printf(device);
        default:
            return "Couldn't decline %s. Try again.".printf(device);
        }
    }

    public static string problem(string code) {
        switch (code) {
        case "github_sign_in_required":
            return "Sign in to GitHub again.";
        case "github_rate_limited":
            return "GitHub is limiting requests. Try again later.";
        case "github_offline":
            return "Couldn't reach GitHub. Check your connection, then try again.";
        case "github_forbidden":
        case "github_not_found":
            return "GitHub doesn't let this account see everything it needs to.";
        case "keyring_unavailable":
            return "Holder could not access your keyring. Unlock it, then try again.";
        default:
            return "GitHub gave an unexpected answer. Try again.";
        }
    }

    private static string devices(int count) {
        return count == 1 ? "1 device" : "%d devices".printf(count);
    }
}

}
