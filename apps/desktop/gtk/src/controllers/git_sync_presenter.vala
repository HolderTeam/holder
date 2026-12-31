namespace HolderLinux {

internal class GitSyncPresenter : Object { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static string web_url_from_remote(string remote_url) {
        var remote = remote_url.strip();
        if (remote.has_prefix("http://") || remote.has_prefix("https://")) {
            return strip_git_suffix(remote);
        }
        if (remote.has_prefix("git@")) {
            var separator = remote.index_of(":");
            if (separator > 4 && separator + 1 < remote.length) {
                var host = remote.substring(4, separator - 4);
                var path = remote.substring(separator + 1);
                return "https://%s/%s".printf(host, strip_git_suffix(path));
            }
        }
        if (remote.has_prefix("ssh://")) {
            var remainder = remote.substring("ssh://".length);
            var slash = remainder.index_of("/");
            if (slash > 0 && slash + 1 < remainder.length) {
                var authority = remainder.substring(0, slash);
                var at = authority.last_index_of("@");
                var host = at >= 0 ? authority.substring(at + 1) : authority;
                var path = remainder.substring(slash + 1);
                return "https://%s/%s".printf(host, strip_git_suffix(path));
            }
        }
        return "";
    }

    private static string strip_git_suffix(string value) {
        return value.has_suffix(".git") ? value.substring(0, value.length - 4) : value;
    }

    internal static bool is_failed_status(string status) {
        return status.contains("fail") || status.contains("error") ||
               status.contains("denied") || status.contains("conflict");
    }
}

}
