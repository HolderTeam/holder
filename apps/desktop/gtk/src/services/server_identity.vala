namespace HolderLinux {

// The key an SSH server says is its own, for someone to check before Holder trusts it.
public class ServerIdentity : Object {
    public string host { get; construct; }
    // Its line for the known_hosts file.
    public string known_hosts_line { get; construct; }
    // As ssh and Git hosts' own pages show it: SHA256:…
    public string fingerprint { get; construct; }

    public ServerIdentity(string host, string known_hosts_line, string fingerprint) {
        Object(host: host, known_hosts_line: known_hosts_line, fingerprint: fingerprint);
    }

    // Splits git@host:path or ssh://git@host:port/path. False when it's neither.
    public static bool parse_address(string address, out string host, out string port) {
        host = "";
        port = "22";
        try {
            MatchInfo match;
            var url = new Regex("^ssh://(?:[^@/]+@)?([A-Za-z0-9._-]+|\\[[0-9A-Fa-f:.]+\\])(?::([0-9]{1,5}))?/.+$");
            var short_form = new Regex("^(?:[^@/:]+@)?([A-Za-z0-9._-]+|\\[[0-9A-Fa-f:.]+\\]):.+$");
            if (url.match(address, 0, out match)) {
                var given = match.fetch(2);
                if (given != null && given != "") port = (!) given;
            } else if (address.contains("://") || !short_form.match(address, 0, out match)) {
                return false;
            }
            host = ((!) match.fetch(1)).replace("[", "").replace("]", "");
        } catch (RegexError e) {
            return false; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the patterns are constant
        }
        // A name that starts like an option would be read as one by the ssh tools.
        return !host.has_prefix("-");
    }

    // The best key in what ssh-keyscan printed, or null if there is none.
    public static ServerIdentity? from_scan(string host, string output) {
        foreach (var type in new string[] { "ssh-ed25519", "ecdsa-sha2-nistp256", "ssh-rsa" }) {
            foreach (var line in output.split("\n")) {
                var parts = line.strip().split(" ");
                if (line.has_prefix("#") || parts.length != 3 || parts[1] != type) continue;
                var key = Base64.decode(parts[2]);
                if (key.length == 0) continue;
                var sum = new Checksum(ChecksumType.SHA256);
                sum.update(key, key.length);
                var digest = new uint8[32];
                size_t length = 32;
                sum.get_digest(digest, ref length);
                return new ServerIdentity(host, line.strip(), "SHA256:" + Base64.encode(digest).replace("=", ""));
            }
        }
        return null;
    }
}

public class KnownServers : Object {
    private static string path_in(string home) {
        return Path.build_filename(home, ".ssh", "known_hosts");
    }

    // Whether this device already knows the server by some key.
    public static async bool knows(GitSyncController controller, string home, string host, string port) {
        var name = port == "22" ? host : "[%s]:%s".printf(host, port);
        var found = yield controller.run_command({ "ssh-keygen", "-F", name, "-f", path_in(home) });
        return found.exit_code == 0 && found.output != "";
    }

    public static async ServerIdentity? ask(GitSyncController controller, string host, string port) {
        var scan = yield controller.run_command({
            "ssh-keyscan", "-T", "10", "-p", port, "-t", "ed25519,ecdsa,rsa", host
        });
        return ServerIdentity.from_scan(host, scan.output);
    }

    public static void trust(string home, ServerIdentity identity) throws Error {
        var path = path_in(home);
        if (DirUtils.create_with_parents(Path.get_dirname(path), 0700) != 0) {
            throw new IOError.FAILED("Couldn't make the folder for %s.", path);
        }
        var existing = "";
        if (FileUtils.test(path, FileTest.EXISTS)) FileUtils.get_contents(path, out existing);
        var gap = existing != "" && !existing.has_suffix("\n") ? "\n" : "";
        var file = File.new_for_path(path).append_to(FileCreateFlags.PRIVATE);
        file.write_all((gap + identity.known_hosts_line + "\n").data, null);
        file.close();
    }
}

}
