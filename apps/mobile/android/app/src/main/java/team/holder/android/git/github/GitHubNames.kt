package team.holder.android.git.github

/** Reads GitHub's names for people, repositories and keys, and what a role lets someone do. */
object GitHubNames {
    /** [text] as a GitHub login, without a leading `@`; null when it can't be one. */
    fun loginName(text: String): String? =
        text.trim().removePrefix("@").takeIf { Regex("""[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})""").matches(it) }

    /** The account ID that Holder put at the end of [title] when it added a device's key for
     * someone; null for any title not shaped that way (`Holder — … (login, #ID)`), such as a key
     * added by hand or by anything else. Only the end counts: the device name before it was the
     * requester's. Only the repository's admins can set a key's title, so that, unlike anything in
     * the repository, says whose device the key is. */
    fun keyTitleUserId(title: String): Long? {
        if (!title.startsWith("Holder — ")) return null
        return Regex("""\([A-Za-z0-9-]+, #([0-9]+)\)$""").find(title)?.groupValues?.get(1)?.toLongOrNull()
    }

    /** [repository] as exactly a GitHub owner and repository name, or null: it may come from a
     * device record, which anyone who can push could have written, and goes into API paths. */
    fun repositoryName(repository: String): Pair<String, String>? {
        val match = Regex("""([A-Za-z0-9-]+)/([A-Za-z0-9._-]+)""").matchEntire(repository) ?: return null
        val (owner, repo) = match.destructured
        return if (repo == "." || repo == "..") null else owner to repo
    }

    /** Whether a collaborator `permission` (admin, write, read, none) lets them push. */
    internal fun canPush(permission: String?): Boolean = permission == "admin" || permission == "write"
}
