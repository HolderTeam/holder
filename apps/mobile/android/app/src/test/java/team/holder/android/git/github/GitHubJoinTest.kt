package team.holder.android.git.github

import kotlinx.coroutines.runBlocking
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Response
import okhttp3.ResponseBody.Companion.toResponseBody
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class GitHubJoinTest {
    /** GitHub as the invited person sees it: [open] are the invitations that can be accepted. */
    private class Fake(
        var access: RepositoryAccess = RepositoryAccess.NotVisible,
        val open: MutableSet<Long> = mutableSetOf(),
        val listed: List<MyInvitation> = emptyList(),
        val afterRefusal: RepositoryAccess? = null,
    ) : GitHubJoin.Steps {
        val accepted = mutableListOf<Long>()
        override suspend fun access(): GitHubResult<RepositoryAccess> = GitHubResult.Success(access)
        override suspend fun accept(invitationId: Long): GitHubResult<Boolean> {
            val took = open.remove(invitationId)
            if (took) accepted += invitationId else afterRefusal?.let { access = it }
            return GitHubResult.Success(took)
        }
        override suspend fun myInvitations(): GitHubResult<List<MyInvitation>> = GitHubResult.Success(listed)
    }

    private fun join(fake: Fake, invitationId: Long? = null) = runBlocking { GitHubJoin.join(fake, "alice/family", invitationId) }
    private fun outcome(outcome: JoinOutcome) = GitHubResult.Success(outcome)
    private fun mine(id: Long, expired: Boolean = false, repository: String = "Alice/Family") = MyInvitation(repository, id, expired)

    @Test
    fun `the invitation the file names is accepted, with nothing to look up`() {
        val fake = Fake(open = mutableSetOf(7))
        assertEquals(outcome(JoinOutcome.Joined), join(fake, 7))
        assertEquals(listOf(7L), fake.accepted)
    }

    @Test
    fun `without one in the file, their own for this repository is found, past an old one`() {
        val fake = Fake(open = mutableSetOf(8, 9), listed = listOf(mine(6, expired = true), mine(9, repository = "alice/other"), mine(8)))
        assertEquals(outcome(JoinOutcome.Joined), join(fake))
        assertEquals(listOf(8L), fake.accepted)
    }

    @Test
    fun `someone who can already push accepts nothing`() {
        val fake = Fake(access = RepositoryAccess.Write, open = mutableSetOf(7))
        assertEquals(outcome(JoinOutcome.AlreadyIn), join(fake, 7))
        assertTrue(fake.accepted.isEmpty())
        // Accepted a moment ago on GitHub, or on another device.
        assertEquals(outcome(JoinOutcome.AlreadyIn), join(Fake(afterRefusal = RepositoryAccess.Write), 7))
    }

    @Test
    fun `a file meant for someone else, an old invitation and none are told apart`() {
        assertEquals(outcome(JoinOutcome.NotInvited), join(Fake(), 7))
        assertEquals(outcome(JoinOutcome.InvitationExpired), join(Fake(listed = listOf(mine(6, expired = true)))))
        // A repository anyone can read still brings its cards.
        assertEquals(outcome(JoinOutcome.ReadOnly), join(Fake(access = RepositoryAccess.Read)))
        assertEquals(listOf(true, true, true, false, false), JoinOutcome.entries.map { it.canFetch })
    }

    @Test
    fun `a failure is passed on, never taken for an answer`() {
        val failure = GitHubResult.Failure(GitHubError.Unexpected(500, "down"))
        val steps = object : GitHubJoin.Steps {
            override suspend fun access() = GitHubResult.Success(RepositoryAccess.NotVisible)
            override suspend fun accept(invitationId: Long) = failure
            override suspend fun myInvitations() = failure
        }
        assertEquals(failure, runBlocking { GitHubJoin.join(steps, "alice/family", 7) })
        assertEquals(failure, runBlocking { GitHubJoin.join(steps, "alice/family", null) })
    }

    private fun answering(code: Int, body: String, seen: MutableList<String> = mutableListOf()) = OkHttpClient.Builder().addInterceptor { chain ->
        seen += "${chain.request().method} ${chain.request().url.encodedPath}"
        Response.Builder().request(chain.request()).protocol(Protocol.HTTP_1_1).code(code).message("").body(body.toResponseBody()).build()
    }.build()

    @Test
    fun `accepting reads GitHub's answers`() {
        val seen = mutableListOf<String>()
        assertEquals(GitHubResult.Success(true), GitHubApi.acceptInvitation(answering(204, "", seen), "t", 7))
        assertEquals(listOf("PATCH /user/repository_invitations/7"), seen)
        assertEquals(GitHubResult.Success(true), GitHubApi.acceptInvitation(answering(304, ""), "t", 7))
        assertEquals(GitHubResult.Success(false), GitHubApi.acceptInvitation(answering(404, "{}"), "t", 7))
        assertTrue(GitHubApi.acceptInvitation(answering(500, "{}"), "t", 7) is GitHubResult.Failure)
    }

    @Test
    fun `inviting gives the invitation's ID, and a missing one stays unknown`() {
        assertEquals(GitHubResult.Success(InviteResponse.Invited(42)), GitHubApi.inviteCollaborator(answering(201, """{"id":42}"""), "t", "alice", "family", "bob"))
        assertEquals(GitHubResult.Success(InviteResponse.Invited(null)), GitHubApi.inviteCollaborator(answering(201, ""), "t", "alice", "family", "bob"))
    }

    @Test
    fun `their own invitations are read with the repository and whether they ran out`() {
        val json = """[{"id":1,"expired":true,"repository":{"full_name":"alice/family"}},{"id":2,"repository":{"full_name":"carol/notes"}},{"id":0}]"""
        assertEquals(listOf(MyInvitation("alice/family", 1, true), MyInvitation("carol/notes", 2, false)), Contributors.parseMyInvitations(json))
    }

    @Test
    fun `being signed in is enough to join, without Holder's app on the account`() {
        assertTrue(GitHubStatus.InstallationRequired("https://github.com/apps/holder").isSignedIn)
        assertTrue(GitHubStatus.Connected("bob", "https://github.com/settings").isSignedIn)
        assertFalse(GitHubStatus.NotConnected.isSignedIn)
        assertFalse(GitHubStatus.AuthorizationRequired().isSignedIn)
    }
}
