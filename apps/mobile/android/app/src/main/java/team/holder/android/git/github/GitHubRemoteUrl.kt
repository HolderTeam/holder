package team.holder.android.git.github

private val REMOTE = Regex("""^(?:([A-Za-z]+)://)?(?:[^/]*@)?([^/@]+?)$""")
private val NAME = Regex("""[A-Za-z0-9._-]+""")

/** The owner and repository a Git remote on GitHub names; null for any other host, and for
 * anything that isn't an address. Reads the same forms as Core's `github_repository`, so a project
 * that one device can sync and share isn't a stranger to another: `git@github.com:owner/repo.git`,
 * which Holder itself makes, and `ssh://` and `https://` addresses typed by hand. */
fun parseGitHubOwnerRepo(remoteUrl: String): Pair<String, String>? {
    val hasScheme = "://" in remoteUrl
    val hostStart = if (hasScheme) remoteUrl.indexOf("://") + 3 else 0
    val hostEnd = remoteUrl.indexOf(if (hasScheme) '/' else ':', hostStart)
    if (hostEnd < 0) return null
    val (scheme, host) = REMOTE.matchEntire(remoteUrl.substring(0, hostEnd))?.destructured ?: return null
    val onGitHub = when (scheme.lowercase()) {
        "" -> host.lowercase() == "github.com"
        "ssh" -> host.lowercase() in setOf("github.com", "github.com:22", "ssh.github.com:443")
        "https" -> host.lowercase() in setOf("github.com", "github.com:443")
        else -> false
    }
    if (!onGitHub) return null
    val parts = remoteUrl.substring(hostEnd + 1).removeSuffix("/").removeSuffix(".git").split('/')
    if (parts.size != 2 || parts.any { !NAME.matches(it) || it == "." || it == ".." }) return null
    return parts[0] to parts[1]
}
