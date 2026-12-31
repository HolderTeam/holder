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
    fun onlyOwnersAndCollaboratorsCanPush() {
        assertEquals(listOf(RepositoryAccess.Admin, RepositoryAccess.Write), RepositoryAccess.entries.filter { it.canPush })
    }

    @Test
    fun `an organisation is told from a person`() {
        fun isOrganisation(status: Int, body: String) = (GitHubApi.isOrganisationFrom(status, body) as GitHubResult.Success).value
        assertTrue(isOrganisation(200, """{"login":"alices-club","type":"Organization"}"""))
        assertFalse(isOrganisation(200, """{"login":"bob","type":"User"}"""))
        assertFalse(isOrganisation(404, ""))
        assertTrue(GitHubApi.isOrganisationFrom(500, "oops") is GitHubResult.Failure)
    }
}
