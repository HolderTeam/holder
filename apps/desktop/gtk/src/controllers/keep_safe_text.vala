namespace HolderLinux {

// What Desktop says about keeping a project on a server.
public class KeepSafeText : Object {
    public const string WEB_ADDRESS =
        "That's a web address. Holder needs the SSH one, like git@example.com:alice/notes.git, because it signs in " +
        "with a key and not a password.";

    public const string CANT_IDENTIFY =
        "This device doesn't know that server, and Holder couldn't read the server's key to show you. " +
        "Check the address, or connect to it once with ssh.";

    // After new_server and the key itself.
    public const string TRUST_IF =
        "If that matches what the server's own page or its owner says, trust it. You're only asked once.";

    public static bool is_unknown_server(string status) {
        return status == "unknown_server" || status == "server_changed";
    }

    public static string new_server(ServerIdentity server) {
        return "This device hasn't connected to %s before. The server's key is:".printf(server.host);
    }

    public static string server_changed(string host, bool trusted_elsewhere) {
        if (trusted_elsewhere) {
            return ("%s has a different key from the one this device knows it by, so Holder didn't connect. You've " +
                "already trusted its new key on another of your devices. To use it here too, remove the old one with " +
                "ssh-keygen -R, then try again.").printf(host);
        }
        return ("%s has a different key from the one this device knows it by, so Holder didn't connect. Someone may be " +
            "pretending to be it. Ask whoever runs it whether its key changed.").printf(host);
    }

    // GitHub shows a repository's web address first. Its SSH one works with a sign-in too. Others are left as they are.
    public static string ssh_address(string typed) {
        var address = typed.strip();
        MatchInfo found;
        try {
            var web = new Regex("^https?://(?:www\\.)?github\\.com/([^/?#]+)/([^/?#]+?)(?:\\.git)?/?$", RegexCompileFlags.CASELESS);
            if (web.match(address, 0, out found)) {
                return "git@github.com:%s/%s.git".printf((!) found.fetch(1), (!) found.fetch(2));
            }
        } catch (RegexError e) {
            assert_not_reached();
        }
        return address;
    }

    public static bool is_web_address(string address) {
        var lower = address.down();
        return lower.has_prefix("http://") || lower.has_prefix("https://");
    }

    // Why a server couldn't be used, and what to do about it.
    public static string not_connected(string status, string problem) {
        switch (status) {
        case "auth_failed":
            return "The server didn't let Holder in. Check that this device's key is on your account there. If the " +
                "key has a passphrase, load it with ssh-add first.";
        case "not_found":
            return "The server has no repository at that address, or doesn't show it to you. Check the address, and " +
                "that this device's key is on your account there.";
        case "network_error":
            return "Couldn't reach the server. Check the address and your connection.\n%s".printf(problem);
        case "invalid_remote_url":
            return "That doesn't look like a repository's address. It should be like git@example.com:alice/notes.git.";
        default:
            return "Couldn't set it up. %s".printf(problem);
        }
    }

    // The public half of the key Holder's Git uses; empty when there is none.
    public static string public_key_in(string home) {
        foreach (var name in new string[] { "id_ed25519", "id_rsa" }) {
            string content;
            try {
                if (FileUtils.get_contents(Path.build_filename(home, ".ssh", name + ".pub"), out content) &&
                    content.strip() != "") {
                    return content.strip();
                }
            } catch (FileError e) {
                continue;
            }
        }
        return "";
    }
}

}
