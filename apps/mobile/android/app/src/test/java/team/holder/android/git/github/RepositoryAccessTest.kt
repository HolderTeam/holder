package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class RepositoryAccessTest {
    private fun access(status: Int, body: String) =
        (GitHubApi.repositoryAccessFrom(status, body) as GitHubResult.Success).value

    @Test
    fun readsTheAccountsPermissionsFromTheRepository() {
        assertEquals(RepositoryAccess.Admin, access(200, """{"permissions":{"admin":true,"push":true,"pull":true}}"""))
        assertEquals(RepositoryAccess.Write, access(200, """{"permissions":{"admin":false,"push":true,"pull":true}}"""))
        assertEquals(RepositoryAccess.Read, access(200, """{"permissions":{"admin":false,"push":false,"pull":true}}"""))
        assertEquals(RepositoryAccess.Unknown, access(200, """{"name":"repo"}"""))
        assertEquals(RepositoryAccess.NotVisible, access(404, """{"message":"Not Found"}"""))
    }

    @Test
    fun otherErrorsAreFailures() {
        assertTrue(GitHubApi.repositoryAccessFrom(500, "oops") is GitHubResult.Failure)
    }

    @Test
    fun githubsAnswerDecidesOverTheOwnersName() {
        // An organisation's admin, and an owner renamed since the remote was set.
        assertTrue(canAddDevices(RepositoryAccess.Admin, "alice", "acme"))
        // A collaborator, even one whose login matches a stale owner name.
        assertFalse(canAddDevices(RepositoryAccess.Write, "alice", "alice"))
        assertFalse(canAddDevices(RepositoryAccess.Read, "alice", "bob"))
    }

    @Test
    fun theOwnersNameDecidesWhenGitHubCantSay() {
        // Not shown to the app: the owner still goes on to grant Holder's app access.
        assertTrue(canAddDevices(RepositoryAccess.NotVisible, "Alice", "alice"))
        assertFalse(canAddDevices(RepositoryAccess.NotVisible, "bob", "alice"))
        // Shown without permissions, as GitHub can for a public repository.
        assertTrue(canAddDevices(RepositoryAccess.Unknown, "alice", "alice"))
        assertFalse(canAddDevices(RepositoryAccess.Unknown, "bob", "alice"))
        // The check itself failed.
        assertTrue(canAddDevices(null, "alice", "alice"))
        assertFalse(canAddDevices(null, "bob", "alice"))
    }
}
