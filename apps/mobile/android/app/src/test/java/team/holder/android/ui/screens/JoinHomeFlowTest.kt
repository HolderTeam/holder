package team.holder.android.ui.screens

import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.cancelChildren
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout
import kotlinx.coroutines.yield
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ConflictException
import team.holder.android.contract.HomeToJoin
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.sync.JoinState
import team.holder.android.sync.JoiningGivenUp

class JoinHomeFlowTest {
    private val asked = mutableListOf<Boolean>()
    private val joins = mutableListOf<String>()
    private val refusals = mutableListOf<String>()
    private var kept: String? = null
    private val everKept = mutableListOf<String>()
    private var reads = 0
    private var ownSyncs = false
    private var access: HomeAccess = HomeAccess.Ready()
    private var address = "https://github.com/alice/home.git"

    private fun found() = HomeToJoin(
        address, address.substringAfter("//").substringBefore("/"),
        account = "alice".takeIf { "github.com" in address }, computer = "laptop", homeCode = "73de d337 47e5",
    )

    private fun CoroutineScope.flow() = JoinHomeFlow(
        this,
        read = { code ->
            reads++
            when (code) {
                "good" -> found()
                "mine" -> throw ConflictException("conflict: this device already has this Home")
                else -> throw InvalidArgumentException("not one")
            }
        },
        access = { _, _, signIn -> asked += signIn; access },
        join = { code, _, _, report ->
            joins += code
            val no = refusals.removeFirstOrNull()
            if (no != null) report(JoinState.NotLetIn(no)) else { report(JoinState.ShowNumber("123456")); awaitCancellation() }
        },
        ownHome = { OwnHome(3, syncs = ownSyncs) },
        key = { "a key" },
        keep = { code, _ -> kept = code; code?.let { everKept += it } },
        now = { 0 },
    )

    private suspend inline fun <reified T : JoinHomeStep> JoinHomeFlow.reach(crossinline which: (T) -> Boolean = { true }): T =
        withTimeout(5_000) { step.first { it is T && which(it) } as T }

    private fun test(block: suspend CoroutineScope.() -> Unit) = runBlocking {
        block()
        coroutineContext.cancelChildren()
    }

    @Test
    fun `nothing is asked before the person says that it's theirs`() = test {
        val flow = flow()
        flow.scan()
        flow.scanned("good")
        assertEquals(JoinHomeStep.IsItYours(found(), 3), flow.reach<JoinHomeStep.IsItYours>())
        assertNull(kept)
        assertTrue(asked.isEmpty() && joins.isEmpty())
        flow.itsMine()
        assertEquals(JoinState.ShowNumber("123456"), flow.reach<JoinHomeStep.Joining>().state)
        assertEquals(listOf("good"), joins)
    }

    @Test
    fun `the person hears that the other devices of this phone's Home move too`() = test {
        ownSyncs = true
        val flow = flow()
        flow.open("good", 0)
        val step = flow.reach<JoinHomeStep.IsItYours>()
        assertTrue(step.ownSyncs)
        assertTrue("they move there too" in whatYouShare(step.cards, step.ownSyncs))
        assertTrue("they move there too" !in whatYouShare(3))
    }

    @Test
    fun `others who can use the repository are named before anything is asked for`() = test {
        val flow = flow()
        flow.itsMyOwnCode()
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        access = HomeAccess.Ready(listOf("bob"))
        flow.itsMine()
        assertEquals(JoinHomeStep.NotOnlyYou("alice/home", listOf("bob")), flow.reach<JoinHomeStep.NotOnlyYou>())
        assertTrue(joins.isEmpty())
        flow.itsMyOwnCode()
        flow.reach<JoinHomeStep.Joining>()
        assertEquals(listOf("good"), joins)
    }

    @Test
    fun `giving up waits until Home is gone again`() = test {
        val removed = CompletableDeferred<Unit>()
        var why: Throwable? = null
        val flow = JoinHomeFlow(
            this,
            read = { HomeToJoin(address, "github.com") },
            access = { _, _, _ -> access },
            join = { _, _, _, report ->
                report(JoinState.Fetching("no network"))
                try {
                    awaitCancellation()
                } catch (cancelled: CancellationException) {
                    why = cancelled
                    withContext(NonCancellable) { removed.await() }
                    throw cancelled
                }
            },
            ownHome = { null },
            key = { "a key" },
            now = { 0 },
        )
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.giveUp() // Nothing to give up yet.
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining>()
        flow.giveUp()
        yield()
        assertEquals(JoinHomeStep.Joining(JoinState.Stopping), flow.step.value)
        removed.complete(Unit)
        flow.reach<JoinHomeStep.Start>()
        assertTrue(why is JoiningGivenUp)
    }

    @Test
    fun `cancelling at the number takes back a Home that comes just then`() = test {
        val ended = CompletableDeferred<Throwable>()
        val flow = JoinHomeFlow(
            this,
            read = { HomeToJoin(address, "github.com") },
            access = { _, _, _ -> access },
            join = { _, _, _, report ->
                report(JoinState.ShowNumber("123456"))
                try {
                    awaitCancellation()
                } catch (cancelled: CancellationException) {
                    ended.complete(cancelled)
                    throw cancelled
                }
            },
            ownHome = { null },
            key = { "a key" },
            now = { 0 },
        )
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining>()
        flow.startOver()
        assertEquals(JoinHomeStep.Start, flow.step.value)
        assertTrue(ended.await() is JoiningGivenUp)
    }

    @Test
    fun `a new attempt waits until the one before has ended`() = test {
        val ended = CompletableDeferred<Unit>()
        val calls = mutableListOf<String>()
        val flow = JoinHomeFlow(
            this,
            read = { HomeToJoin(address, "github.com") },
            access = { _, _, _ -> access },
            join = { code, _, _, report ->
                calls += "ask $code"
                report(JoinState.ShowNumber("123456"))
                try {
                    awaitCancellation()
                } finally {
                    withContext(NonCancellable) { ended.await() } // It still waits for the network.
                    calls += "stop $code"
                }
            },
            ownHome = { null },
            key = { "a key" },
            now = { 0 },
        )
        flow.open("one", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.ShowNumber }
        flow.startOver()
        flow.open("two", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining>()
        repeat(5) { yield() }
        val early = calls.toList()
        ended.complete(Unit) // First, or a failure here would never end.
        assertEquals(listOf("ask one"), early)
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.ShowNumber }
        assertEquals(listOf("ask one", "stop one", "ask two"), calls)
    }

    @Test
    fun `a late cancel doesn't stop the phone from taking on Home`() = test {
        val switched = CompletableDeferred<Unit>()
        val flow = JoinHomeFlow(
            this,
            read = { HomeToJoin(address, "github.com") },
            access = { _, _, _ -> access },
            join = { _, _, _, report ->
                report(JoinState.Switching())
                switched.await()
                report(JoinState.Joined)
            },
            ownHome = { null },
            key = { "a key" },
            now = { 0 },
        )
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining>()
        flow.giveUp()
        assertEquals(JoinHomeStep.Joining(JoinState.Switching()), flow.step.value)
        switched.complete(Unit)
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.Joined }
    }

    @Test
    fun `only the person's word goes on from whether the phone was added`() = test {
        val typed = CompletableDeferred<Unit>()
        val flow = JoinHomeFlow(
            this,
            read = { HomeToJoin(address, "github.com") },
            access = { _, _, _ -> access },
            join = { _, _, wasAdded, report ->
                report(JoinState.ShowNumber("123456"))
                typed.await()
                report(JoinState.WasItAdded)
                wasAdded()
                report(JoinState.Joined)
            },
            ownHome = { null },
            key = { "a key" },
            now = { 0 },
        )
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.ShowNumber }
        flow.itWasAdded() // Not asked yet.
        typed.complete(Unit)
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.WasItAdded }
        yield()
        assertEquals(JoinHomeStep.Joining(JoinState.WasItAdded), flow.step.value)
        flow.itWasAdded()
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.Joined }
    }

    @Test
    fun `a few people are named, and more are counted`() {
        assertEquals("bob", named(listOf("bob")))
        assertEquals("a, b, c, d, e and f", named(listOf("a", "b", "c", "d", "e", "f")))
        assertEquals("a, b, c, d, e and 2 others", named(listOf("a", "b", "c", "d", "e", "f", "g")))
    }

    @Test
    fun `someone signed out signs in first`() = test {
        val flow = flow()
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        access = HomeAccess.SignedOut()
        flow.itsMine()
        assertEquals("alice", flow.reach<JoinHomeStep.SignIn>().owner)
        assertNull(kept)
        access = HomeAccess.Ready()
        flow.signIn()
        flow.reach<JoinHomeStep.Joining>()
        // Only while the browser may take the app's place. After that, asking again would look like a second device.
        assertEquals(listOf("good"), everKept)
        assertNull(kept)
        assertEquals(listOf(false, true), asked)
    }

    @Test
    fun `other codes are passed over, and each only once`() = test {
        val flow = flow()
        flow.scanned("good") // Not looking yet.
        assertEquals(0, reads)
        flow.scan()
        flow.scanned("poster")
        flow.reach<JoinHomeStep.Scanning> { it.hint != null }
        flow.scanned("poster")
        flow.scanned("good")
        flow.reach<JoinHomeStep.IsItYours>()
        assertEquals(2, reads)
    }

    @Test
    fun `a phone whose Home syncs hears why it can't`() = test {
        val flow = flow()
        flow.open("mine", 0)
        assertEquals("This device already has this Home", flow.reach<JoinHomeStep.Stopped>().reason)
    }

    @Test
    fun `a Home on another server isn't joined over https yet`() = test {
        address = "https://git.example.com/home.git"
        val flow = flow()
        flow.open("good", 0)
        assertNull(flow.reach<JoinHomeStep.IsItYours>().home.account)
        flow.itsMine()
        assertTrue("git.example.com" in flow.reach<JoinHomeStep.Stopped>().reason)
        assertTrue(asked.isEmpty())
    }

    @Test
    fun `starting over forgets the code`() = test {
        val flow = flow()
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.startOver()
        assertEquals(JoinHomeStep.Start, flow.step.value)
        assertNull(kept)
        flow.itsMine()
        assertTrue(joins.isEmpty())
    }

    private class Repository(
        val access: RepositoryAccess = RepositoryAccess.Admin,
        val organisation: Boolean = false,
        val others: List<String> = emptyList(),
    ) : HomeRepository {
        override suspend fun access() = GitHubResult.Success(access)
        override suspend fun isOrganisations() = GitHubResult.Success(organisation)
        override suspend fun others() = GitHubResult.Success(others)
    }

    private fun access(owner: String, login: String?, asks: HomeRepository): HomeAccess =
        runBlocking { homeAccess(owner, "home", login, asks, "https://settings") }

    @Test
    fun `only a Home of one's own is joined`() {
        assertEquals(HomeAccess.Ready(), access("alice", "Alice", Repository()))
        assertEquals(HomeAccess.Ready(listOf("bob")), access("alices-club", "alice", Repository(RepositoryAccess.Write, organisation = true, others = listOf("bob"))))
        // Bob lets Alice write to his, and has her scan his code.
        val his = access("bob", "alice", Repository(RepositoryAccess.Write)) as HomeAccess.Refused
        assertTrue("in bob's GitHub account" in his.reason && his.url == null)
        // Or has access to one of hers, where he could put his own.
        val shared = access("alice", "alice", Repository(others = listOf("bob"))) as HomeAccess.Refused
        assertTrue("bob can use alice/home too" in shared.reason)
    }

    @Test
    fun `an account that can't write doesn't join`() {
        val own = access("alice", "alice", Repository(RepositoryAccess.NotVisible)) as HomeAccess.Refused
        assertTrue("isn't allowed" in own.reason && own.url == "https://settings")
        val club = access("alices-club", "alice", Repository(RepositoryAccess.Read, organisation = true)) as HomeAccess.Refused
        assertTrue("alice can't change alices-club/home" in club.reason)
    }

    @Test
    fun `a server of their own gets the phone's key first`() = test {
        address = "ssh://git@git.example.com/alice/home.git"
        refusals += listOf("the Git server doesn't know this device yet", "still not")
        val flow = flow()
        flow.keyIsThere() // Nothing to add yet.
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours> { it.home.account == null }
        assertTrue(joins.isEmpty())
        flow.itsMine()
        val first = JoinHomeStep.AddKey("git@git.example.com", "a key", "The Git server doesn't know this device yet.", tried = false)
        assertEquals(first, flow.reach<JoinHomeStep.AddKey>())
        assertEquals("good", kept) // The person goes to another app now.
        flow.keyIsThere()
        assertEquals(first.copy(reason = "Still not.", tried = true), flow.reach<JoinHomeStep.AddKey> { it.tried })
        flow.keyIsThere()
        flow.reach<JoinHomeStep.Joining> { it.state is JoinState.ShowNumber }
        assertNull(kept)
        assertEquals(listOf("good", "good", "good"), joins)
        assertTrue(asked.isEmpty())
    }

    @Test
    fun `GitHub saying no doesn't ask for a key`() = test {
        refusals += "the Git server let this device in, but not to change this repository"
        val flow = flow()
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        flow.itsMine()
        assertEquals("The Git server let this device in, but not to change this repository.", flow.reach<JoinHomeStep.NotAllowed>().reason)
    }
}
