package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Test

/** The same addresses as Core's own test of `github_repository` (GitHubAccount_test.cpp). */
class GitHubRemoteUrlTest {
    @Test
    fun `a GitHub repository is recognised in a project's remote`() {
        for (remote in listOf(
            "git@github.com:alice/notes.git",
            "git@github.com:alice/notes",
            "git@github.com:alice/notes.git/",
            "ssh://git@github.com/alice/notes.git",
            "ssh://git@github.com/alice/notes",
            "ssh://git@ssh.github.com:443/alice/notes.git",
            "https://github.com/alice/notes",
            "https://alice@github.com/alice/notes.git",
            "https://alice:token@GitHub.com:443/alice/notes.git",
            "SSH://git@GitHub.com:22/alice/notes.git",
            "org-1@github.com:alice/notes.git",
        )) assertEquals(remote, "alice" to "notes", parseGitHubOwnerRepo(remote))
    }

    @Test
    fun `any other host, and anything that isn't an address, is not GitHub`() {
        for (remote in listOf(
            "",
            "not a url at all",
            "git@github.com",
            "/srv/git/notes",
            "git@gitlab.com:alice/notes.git",
            "ssh://git@example.com/alice/notes.git",
            "http://github.com/alice/notes",
            "https://github.com.example/alice/notes",
            "https://github.com@example.com/alice/notes",
            "https://github.com:8443/alice/notes",
            "git@example.com:github.com/notes",
            "/srv/git@github.com:alice/notes",
            "file:///github.com/alice/notes",
            "https://example.com/github.com/alice/notes",
            "git@github.com:notes",
            "git@github.com:alice/team/notes",
            "git@github.com:alice/..",
        )) assertEquals(remote, null, parseGitHubOwnerRepo(remote))
    }
}
