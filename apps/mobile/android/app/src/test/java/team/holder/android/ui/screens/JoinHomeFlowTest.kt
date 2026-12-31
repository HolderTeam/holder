package team.holder.android.ui.screens

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.cancelChildren
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ConflictException
import team.holder.android.contract.HomeToJoin
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.git.github.JoinOutcome
import team.holder.android.sync.JoinState

class JoinHomeFlowTest {
    private val asked = mutableListOf<Boolean>()
    private val joins = mutableListOf<String>()
    private var kept: String? = null
    private var reads = 0
    private var access: HomeAccess = HomeAccess.Ready
    private var address = "https://github.com/alice/home.git"

    private fun CoroutineScope.flow() = JoinHomeFlow(
        this,
        read = { code ->
            reads++
            when (code) {
                "good" -> HomeToJoin(address, address.substringAfter("//").substringBefore("/"))
                "mine" -> throw ConflictException("conflict: this device's Home syncs somewhere of its own")
                else -> throw InvalidArgumentException("not one")
            }
        },
        access = { _, _, signIn -> asked += signIn; access },
        join = { code, _, report -> joins += code; report(JoinState.ShowNumber("123456")); awaitCancellation() },
        homeCards = { 3 },
        keep = { code, _ -> kept = code },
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
        assertEquals(JoinHomeStep.IsItYours("github.com", address, "alice", 3), flow.reach<JoinHomeStep.IsItYours>())
        assertEquals("good", kept)
        assertTrue(asked.isEmpty() && joins.isEmpty())
        flow.itsMine()
        assertEquals(JoinState.ShowNumber("123456"), flow.reach<JoinHomeStep.Joining>().state)
        assertEquals(listOf("good"), joins)
        // Asked again after the app was closed, it would look like a second device.
        assertNull(kept)
    }

    @Test
    fun `someone signed out signs in first`() = test {
        val flow = flow()
        flow.open("good", 0)
        flow.reach<JoinHomeStep.IsItYours>()
        access = HomeAccess.SignedOut()
        flow.itsMine()
        assertEquals("alice", flow.reach<JoinHomeStep.SignIn>().owner)
        assertEquals("good", kept)
        access = HomeAccess.Ready
        flow.signIn()
        flow.reach<JoinHomeStep.Joining>()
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
        assertEquals("This device's Home syncs somewhere of its own", flow.reach<JoinHomeStep.Stopped>().reason)
    }

    @Test
    fun `a Home on another server isn't joined yet`() = test {
        address = "https://git.example.com/home.git"
        val flow = flow()
        flow.open("good", 0)
        assertNull(flow.reach<JoinHomeStep.IsItYours>().owner)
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

    @Test
    fun `only an account that can write joins`() {
        assertNull(homeRefusedText("alice", "home", "alice", JoinOutcome.AlreadyIn))
        assertTrue("isn't allowed" in homeRefusedText("alice", "home", "Alice", JoinOutcome.NotInvited)!!)
        assertTrue("signed in to GitHub as bob" in homeRefusedText("alice", "home", "bob", JoinOutcome.ReadOnly)!!)
    }
}
