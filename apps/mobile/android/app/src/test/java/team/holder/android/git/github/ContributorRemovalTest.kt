package team.holder.android.git.github

import kotlinx.coroutines.runBlocking
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Response
import okhttp3.ResponseBody.Companion.toResponseBody
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.ui.Output

class ContributorRemovalTest {
    private val owner = Contributor.Member("Owner", owner = true, id = 1)
    private val bob = Contributor.Member("bob", owner = false, id = 2)
    private val bobsPhone = RepositoryKey(10, "Holder — notes — Bob's phone (bob, #2)")
    private val bobsTablet = RepositoryKey(11, "Holder — notes — Tablet (bob, #2)")
    private val carolsPhone = RepositoryKey(12, "Holder — notes — Carol's phone (carol, #3)")
    private val daveLaptop = RepositoryKey(13, "Holder — notes — Laptop (dave, #4)")

    /** GitHub as a test wants it: bob gone once asked, and every call answered as set. */
    private class FakeSteps(
        var after: List<Contributor>,
        val keys: List<RepositoryKey>,
        val access: (Long) -> GitHubConnection.DeviceAccess = { GitHubConnection.DeviceAccess.Lost("someone") },
        val removeKey: (Long) -> GitHubConnection.RemoveOutcome = { GitHubConnection.RemoveOutcome.Removed },
        val login: (Long) -> GitHubResult<String?> = { GitHubResult.Success("bob") },
    ) : ContributorRemoval.Steps {
        val removed = mutableListOf<Long>()
        val asked = mutableListOf<Contributor>()
        override suspend fun ask(contributor: Contributor): GitHubResult<Unit> {
            asked += contributor
            return GitHubResult.Success(Unit)
        }
        override suspend fun currentLogin(userId: Long) = login.invoke(userId)
        override suspend fun contributors(): GitHubResult<List<Contributor>> = GitHubResult.Success(after)
        override suspend fun access(userId: Long) = access.invoke(userId)
        override suspend fun keys(): GitHubResult<List<RepositoryKey>> = GitHubResult.Success(keys)
        override suspend fun removeKey(keyId: Long): GitHubConnection.RemoveOutcome {
            removed += keyId
            return removeKey.invoke(keyId)
        }
    }

    @Test
    fun `every page is read until one comes back short`() {
        val asked = mutableListOf<Int>()
        val all = GitHubApi.allPages { page ->
            asked += page
            val size = if (page < 3) 100 else 3
            GitHubResult.Success(List(size) { "$page-$it" } to size)
        }
        assertEquals(listOf(1, 2, 3), asked)
        assertEquals(203, (all as GitHubResult.Success).value.size)

        val error = GitHubError.Unexpected(500, "boom")
        assertEquals(
            GitHubResult.Failure(error),
            GitHubApi.allPages<String> { page -> if (page == 1) GitHubResult.Success(List(100) { "x" } to 100) else GitHubResult.Failure(error) },
        )
    }

    @Test
    fun `a device is offered for removal only when GitHub says its person can't push`() {
        val access = mapOf(
            2L to GitHubConnection.DeviceAccess.Lost("bob"),
            3L to GitHubConnection.DeviceAccess.Kept("carol"),
            4L to GitHubConnection.DeviceAccess.Unknown(GitHubError.Unexpected(500, "boom")),
        )
        assertEquals(listOf(bobsPhone), Contributors.accessLost(listOf(bobsPhone, carolsPhone, daveLaptop), access))
    }

    @Test
    fun `removing bob deletes only his devices`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = listOf(bobsPhone, carolsPhone, bobsTablet))
        assertEquals(RemovalOutcome.Removed(2, 0), ContributorRemoval.removeNow(steps, bob))
        assertEquals(listOf(10L, 11L), steps.removed)
    }

    @Test
    fun `someone who can still push through a team keeps their devices`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = listOf(bobsPhone), access = { GitHubConnection.DeviceAccess.Kept("bob") })
        assertEquals(RemovalOutcome.AccessElsewhere, ContributorRemoval.removeNow(steps, bob))
        assertEquals(emptyList<Long>(), steps.removed)
    }

    @Test
    fun `a key that fails to go counts as left, and the others still go`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = listOf(bobsPhone, bobsTablet), removeKey = { id ->
            if (id == 10L) throw IllegalStateException("credentials unreadable") else GitHubConnection.RemoveOutcome.Removed
        })
        assertEquals(RemovalOutcome.Removed(1, 1), ContributorRemoval.removeNow(steps, bob))
        assertEquals(listOf(10L, 11L), steps.removed)
        assertEquals(1, ContributorRemoval.deleteKeys(steps, listOf(bobsPhone)))
    }

    @Test
    fun `a failure after GitHub removed someone still reports them removed`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = listOf(bobsPhone), access = { throw IllegalStateException("credentials unreadable") })
        val outcome = ContributorRemoval.removeNow(steps, bob)
        assertEquals(RemovalOutcome.Removed(0, 0, GitHubError.Unexpected(null, "credentials unreadable")), outcome)
        assertEquals(
            Output.needsYou("Removed bob, but couldn't check whether their devices can still sync. Open this page again to check.", "credentials unreadable"),
            removalMessage(bob, outcome) { (it as GitHubError.Unexpected).body },
        )
    }

    @Test
    fun `the owner hears when access remains through an organization`() {
        assertEquals(
            Output.needsYou("Removed bob as a collaborator, but they still have access through an organization, so their devices were left as they are."),
            removalMessage(bob, RemovalOutcome.AccessElsewhere) { "" },
        )
    }

    @Test
    fun `a listed device is kept if its person can push again by the time Remove is confirmed`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = emptyList(), access = { GitHubConnection.DeviceAccess.Kept("bob") })
        val outcome = ContributorRemoval.removeLeftoverNow(steps, bobsPhone)
        assertEquals(LeftoverRemoval.Kept("bob"), outcome)
        assertEquals(emptyList<Long>(), steps.removed)
        assertEquals(
            Output.needsYou("bob can push to this project again, so Bob's phone was kept."),
            leftoverMessage(bobsPhone, outcome) { "" },
        )
    }

    @Test
    fun `a listed device is kept when GitHub can't say whether its person can push`() = runBlocking {
        val error = GitHubError.Unexpected(404, "Not Found")
        val steps = FakeSteps(after = listOf(owner), keys = emptyList(), access = { GitHubConnection.DeviceAccess.Unknown(error) })
        assertEquals(LeftoverRemoval.Unchecked(error), ContributorRemoval.removeLeftoverNow(steps, bobsPhone))
        val throwing = FakeSteps(after = listOf(owner), keys = emptyList(), access = { throw IllegalStateException("credentials unreadable") })
        assertEquals(
            LeftoverRemoval.Unchecked(GitHubError.Unexpected(null, "credentials unreadable")),
            ContributorRemoval.removeLeftoverNow(throwing, bobsPhone),
        )
        assertEquals(emptyList<Long>(), steps.removed + throwing.removed)
    }

    @Test
    fun `a listed device whose person still can't push is removed`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = emptyList())
        val outcome = ContributorRemoval.removeLeftoverNow(steps, bobsPhone)
        assertEquals(LeftoverRemoval.Removed, outcome)
        assertEquals(listOf(10L), steps.removed)
        assertNull(leftoverMessage(bobsPhone, outcome) { "" })
    }

    private fun answering(code: Int, body: String) = OkHttpClient.Builder().addInterceptor { chain ->
        Response.Builder().request(chain.request()).protocol(Protocol.HTTP_1_1).code(code).message("").body(body.toResponseBody()).build()
    }.build()

    @Test
    fun `a 404 on the permission check is a failure, not "none"`() {
        assertEquals(
            GitHubResult.Success("none"),
            GitHubApi.collaboratorPermission(answering(200, """{"permission":"none"}"""), "token", "o", "r", "octocat"),
        )
        assertEquals(
            GitHubResult.Failure(GitHubError.Unexpected(404, """{"message":"Not Found"}""")),
            GitHubApi.collaboratorPermission(answering(404, """{"message":"Not Found"}"""), "token", "o", "r", "bob"),
        )
    }

    @Test
    fun `removal goes to the account's login now, not the one the list showed`() = runBlocking {
        val steps = FakeSteps(after = listOf(owner), keys = emptyList(), login = { GitHubResult.Success("bob2") })
        assertEquals(RemovalOutcome.Removed(0, 0), ContributorRemoval.removeNow(steps, bob))
        assertEquals(listOf<Contributor>(bob.copy(login = "bob2")), steps.asked)
    }

    @Test
    fun `nothing is sent when GitHub can't say who the account is now`() = runBlocking {
        val error = GitHubError.Unexpected(500, "boom")
        val failed = FakeSteps(after = listOf(owner, bob), keys = listOf(bobsPhone), login = { GitHubResult.Failure(error) })
        assertEquals(RemovalOutcome.NotRemoved(error), ContributorRemoval.removeNow(failed, bob))
        val throwing = FakeSteps(after = listOf(owner, bob), keys = listOf(bobsPhone), login = { throw IllegalStateException("credentials unreadable") })
        assertEquals(
            RemovalOutcome.NotRemoved(GitHubError.Unexpected(null, "credentials unreadable")),
            ContributorRemoval.removeNow(throwing, bob),
        )
        assertEquals(emptyList<Contributor>(), failed.asked + throwing.asked)
        assertEquals(emptyList<Long>(), failed.removed + throwing.removed)
    }

    @Test
    fun `a deleted account's devices still lose their keys, as keys outlive the account`() = runBlocking {
        val steps = FakeSteps(
            after = listOf(owner, bob),
            keys = listOf(bobsPhone, carolsPhone, bobsTablet),
            access = { error("a deleted account needs no access check") },
            login = { GitHubResult.Success(null) },
        )
        val outcome = ContributorRemoval.removeNow(steps, bob)
        assertEquals(RemovalOutcome.Removed(2, 0, accountGone = true), outcome)
        // No one to remove, so no request for that; only bob's keys go.
        assertEquals(emptyList<Contributor>(), steps.asked)
        assertEquals(listOf(10L, 11L), steps.removed)
        assertEquals(
            Output.done("bob's GitHub account no longer exists. Removed their 2 devices."),
            removalMessage(bob, outcome) { "" },
        )
    }

    @Test
    fun `a deleted account's key that won't go is reported as still syncing`() = runBlocking {
        val steps = FakeSteps(
            after = listOf(owner),
            keys = listOf(bobsPhone, bobsTablet),
            login = { GitHubResult.Success(null) },
            removeKey = { id -> if (id == 11L) GitHubConnection.RemoveOutcome.KeyNotFound else GitHubConnection.RemoveOutcome.Removed },
        )
        val outcome = ContributorRemoval.removeNow(steps, bob)
        assertEquals(RemovalOutcome.Removed(1, 1, accountGone = true), outcome)
        assertEquals(
            Output.needsYou("bob's GitHub account no longer exists, but 1 device of theirs can still sync. Remove it below."),
            removalMessage(bob, outcome) { "" },
        )
        assertEquals(Output.done("bob's GitHub account no longer exists."), removalMessage(bob, RemovalOutcome.Removed(0, 0, accountGone = true)) { "" })
        val error = GitHubError.Unexpected(500, "boom")
        assertEquals(
            Output.needsYou("bob's GitHub account no longer exists, but couldn't check whether their devices can still sync. Open this page again to check.", "boom"),
            removalMessage(bob, RemovalOutcome.Removed(0, 0, error, accountGone = true)) { (it as GitHubError.Unexpected).body },
        )
    }

    @Test
    fun `an invitation is cancelled by its id, with no login to look up`() = runBlocking {
        val invitation = Contributor.Invited("carol", 9)
        val steps = FakeSteps(after = listOf(owner), keys = emptyList(), login = { error("not asked") })
        assertEquals(RemovalOutcome.Cancelled, ContributorRemoval.removeNow(steps, invitation))
        assertEquals(listOf<Contributor>(invitation), steps.asked)
    }
}
