package team.holder.android.git.github

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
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
    ) : ContributorRemoval.Steps {
        val removed = mutableListOf<Long>()
        override suspend fun ask(contributor: Contributor): GitHubResult<Unit> = GitHubResult.Success(Unit)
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
}
