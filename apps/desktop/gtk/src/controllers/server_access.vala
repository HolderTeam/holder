namespace HolderLinux {

// An account on a Git server where Holder can keep every project, each in its own repository.
public class ServerPlace : Object {
    public const string GITLAB_KEYS_PAGE = "https://gitlab.com/-/user_settings/ssh_keys";

    public string folder { get; construct; }
    public bool on_gitlab { get; construct; }

    // As its owner is called in a sentence.
    public string owner { get { return on_gitlab ? "GitLab" : "whoever runs the server"; } }
    public string account { get { return on_gitlab ? "your GitLab account" : "your Git server"; } }

    private ServerPlace(string folder, bool on_gitlab) {
        Object(folder: folder, on_gitlab: on_gitlab);
    }

    // From a username, or the address of someone's page. Null when it's neither.
    public static ServerPlace? gitlab(string typed) {
        var name = typed.strip();
        foreach (var start in new string[] { "https://", "gitlab.com/", "@" }) {
            if (name.has_prefix(start)) name = name.substring(start.length);
        }
        if (name.has_suffix("/")) name = name.substring(0, name.length - 1);
        return Regex.match_simple("^[A-Za-z0-9_][A-Za-z0-9_.-]*(/[A-Za-z0-9_][A-Za-z0-9_.-]*)*$", name)
            ? new ServerPlace("git@gitlab.com:" + name, true) : null;
    }

    // Where Holder put this project, so that others can go there too. Null when somebody else made its repository.
    // The name in the address is the one the project had then, but its ID never changes.
    public static ServerPlace? beside(Project project) {
        var address = project.git_remote_url ?? "";
        var end = address.last_index_of_char('/');
        if (end <= 0) return null;
        var name = address.substring(end + 1);
        if (!name.has_prefix("holder-") || !name.has_suffix(project.project_id + ".git")) return null;
        return new ServerPlace(address.substring(0, end), ServerAccess.is_gitlab(address));
    }

    // From an SSH address like git@example.com:alice. problem says what's wrong with any other.
    public static ServerPlace? at(string typed, out string problem) {
        problem = "";
        var folder = typed.strip();
        while (folder.has_suffix("/")) folder = folder.substring(0, folder.length - 1);
        string host, port;
        if (KeepSafeText.is_web_address(folder)) {
            problem = "That's a web address. Holder needs the SSH one, like git@example.com:alice, because it signs in " +
                "with a key and not a password.";
        } else if (!ServerIdentity.parse_address(folder, out host, out port)) {
            problem = "That doesn't look like an account's address. It should be like git@example.com:alice.";
        } else if (folder.has_suffix(".git")) {
            problem = "That's the address of one repository. Leave out its name, so that it ends with your account.";
        } else {
            return new ServerPlace(folder, false);
        }
        return null;
    }

    // Named as the daemon names them on GitHub, so that no two projects can share one.
    public string address_for(Project project) {
        var lower = project.name.down();
        var name = new StringBuilder();
        foreach (var c in lower.data) {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) name.append_c((char) c);
            else if (name.len > 0 && name.str[name.len - 1] != '-') name.append_c('-');
        }
        if (name.len > 40) name.truncate(40);
        if (name.str.has_suffix("-")) name.truncate(name.len - 1);
        return "%s/holder-%s%s.git".printf(folder, name.len > 0 ? name.str + "-" : "", project.project_id);
    }
}

// How a Git server and this device get to know each other: the server has this device's key, and
// this device has the server's.
public class ServerAccess : Object {
    // As GitLab publishes them: https://docs.gitlab.com/user/gitlab_com/#ssh-host-keys-fingerprints
    private const string[] GITLAB_FINGERPRINTS = {
        "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8",
        "SHA256:HbW3g8zUjNSksFbqTiUWPWg2Bq1x8xdGUrliXFzSnUw",
        "SHA256:ROQFvPThGrW4RuWLoL9tq9I9zJ42fK4XywyRtbOz/EQ"
    };

    private GitSyncController controller;
    private string? home_directory;

    public string public_key { get; private set; default = ""; }
    // A server this device hasn't met, waiting for someone to say it's the right one.
    public ServerIdentity? stranger { get; private set; }

    // What the server answered last, as the daemon calls it.
    public string status { get; private set; default = ""; }

    public bool can_make_key { get { return home_directory != null && public_key == ""; } }

    public ServerAccess(GitSyncController controller, string? home_directory) {
        this.controller = controller;
        this.home_directory = home_directory;
    }

    public void read_key() {
        public_key = home_directory != null ? KeepSafeText.public_key_in((!) home_directory) : "";
    }

    // Why there's no key after all; empty when there is one.
    public async string make_key() {
        read_key();
        if (!can_make_key) return "";
        var folder = Path.build_filename((!) home_directory, ".ssh");
        var path = Path.build_filename(folder, "id_ed25519");
        // A private key without its public half is someone's: it's never written over.
        if (DirUtils.create_with_parents(folder, 0700) == 0 && !FileUtils.test(path, FileTest.EXISTS)) {
            yield controller.generate_ssh_key("Holder on %s".printf(Environment.get_host_name()), path);
        }
        read_key();
        return public_key != "" ? "" : "Couldn't make a key in %s.".printf(folder);
    }

    // For a server this device doesn't know: what to say, with stranger set when it can be trusted.
    // trusted_elsewhere is whether another of the person's devices trusts the key it has now.
    public async string introduce(string address, bool trusted_elsewhere) {
        stranger = null;
        string host = "", port = "";
        if (home_directory == null || !ServerIdentity.parse_address(address, out host, out port)) {
            return KeepSafeText.CANT_IDENTIFY;
        }
        if (yield KnownServers.knows(controller, (!) home_directory, host, port)) {
            return KeepSafeText.server_changed(host, trusted_elsewhere);
        }
        var found = yield KnownServers.ask(controller, host, port);
        if (found == null) return KeepSafeText.CANT_IDENTIFY;
        stranger = found;
        return KeepSafeText.new_server((!) found);
    }

    public void trust() throws Error {
        if (stranger == null || home_directory == null) return;
        KnownServers.trust((!) home_directory, (!) stranger);
        stranger = null;
    }

    public void forget_stranger() {
        stranger = null;
        status = "";
    }

    // Whether the server lets this device in, asked about a repository that needn't be there yet.
    // Says why not; empty when it does.
    public async string check(IHolderApi api, ServerPlace place, Project project) throws Error {
        var problem = yield check_repository(api, project.project_id, place.address_for(project));
        return status == "not_found" ? "" : problem;
    }

    public static bool is_gitlab(string address) {
        string host, port;
        return ServerIdentity.parse_address(address, out host, out port) && host == "gitlab.com";
    }

    // Whether adding this device's key, or trusting the server, is what's missing.
    public static bool can_help(string status) {
        return status == "auth_failed" || KeepSafeText.is_unknown_server(status);
    }

    // The same about a repository that has to be there.
    public async string check_repository(IHolderApi api, string project_id, string address) throws Error {
        stranger = null;
        status = "";
        var found = yield api.test_project_git_remote(project_id, address);
        status = found.status;
        if (KeepSafeText.is_unknown_server(found.status)) {
            var note = yield introduce(address, found.trusted_elsewhere);
            if (!is_gitlab(address) || stranger == null) return note;
            if (!(((!) stranger).fingerprint in GITLAB_FINGERPRINTS)) {
                stranger = null;
                return "Something answered as gitlab.com, but without GitLab's key, so Holder didn't connect. Try " +
                    "again on another network.";
            }
            trust();
            found = yield api.test_project_git_remote(project_id, address);
            status = found.status;
        }
        if (found.status == "reachable") return "";
        return KeepSafeText.not_connected(found.status, found.error_message);
    }
}

}
