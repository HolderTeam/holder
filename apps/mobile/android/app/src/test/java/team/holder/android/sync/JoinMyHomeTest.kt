package team.holder.android.sync

import java.io.IOException
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.AccessDeniedException
import team.holder.android.contract.ConflictException
import team.holder.android.contract.DataCorruptedException
import team.holder.android.contract.HomeJoinProgress
import team.holder.android.contract.Project
import team.holder.android.contract.ProjectPrivacyMode

class JoinMyHomeTest {
    /** Each list says what a call does in turn; the last one stays. */
    private class Steps(
        val asks: List<Exception?> = listOf(null),
        val checks: List<Any> = listOf(answered, joined),
        val fetches: List<Exception?> = listOf(null),
        val use: Exception? = null,
        val here: Set<String> = setOf("own"),
    ) : JoinSteps {
        val calls = mutableListOf<String>()
        var during: (String) -> Unit = {}
        private fun <T> next(name: String, from: List<T>): T {
            val done = calls.count { it == name }
            calls += name
            during(name)
            return from[minOf(done, from.lastIndex)]
        }

        override fun ask(code: String, deviceName: String) { next("ask", asks)?.let { throw it } }
        override fun check(confirmed: Boolean): HomeJoinProgress =
            if (confirmed) joined.also { calls += "confirmed" } else when (val answer = next("check", checks)) {
                is Exception -> throw answer
                else -> answer as HomeJoinProgress
            }
        override fun stop() { calls += "stop" }
        override fun projectIds() = here
        override fun fetch(projectId: String) { next("fetch", fetches)?.let { throw it } }
        override fun useAsHome(projectId: String) { calls += "use $projectId"; use?.let { throw it } }
        var remove: Exception? = null
        override fun remove(projectId: String) { calls += "remove $projectId"; remove?.let { throw it } }
    }

    private var clock = 0L

    private suspend fun join(steps: Steps, wasAdded: suspend () -> Unit = { error("not needed") }, pause: (Long) -> Unit = { clock += it }): List<JoinState> {
        val seen = mutableListOf<JoinState>()
        joinMyHome("code", "Pixel", 0, steps, { clock }, { pause(it) }, wasAdded) { if (seen.lastOrNull() != it) seen += it }
        return seen
    }

    @Test
    fun `Home becomes this phone's once the number was typed`() = runBlocking<Unit> {
        val steps = Steps(checks = listOf(HomeJoinProgress(needsConfirming = false), answered, answered, joined))
        assertEquals(
            listOf(JoinState.Asking(), JoinState.Waiting(), JoinState.ShowNumber("123456"), JoinState.Fetching(), JoinState.Switching, JoinState.Joined),
            join(steps),
        )
        assertEquals("use home", steps.calls.last())
        assertEquals(1, steps.calls.count { it == "stop" })
    }

    @Test
    fun `a lost connection is told and passes`() = runBlocking<Unit> {
        val off = IOException("no network")
        val steps = Steps(asks = listOf(off, null), checks = listOf(answered, off, joined), fetches = listOf(off, null))
        assertEquals(
            listOf(
                JoinState.Asking(), JoinState.Asking("no network"), JoinState.Waiting(), JoinState.ShowNumber("123456"),
                JoinState.ShowNumber("123456", "no network"), JoinState.Fetching(), JoinState.Fetching("no network"),
                JoinState.Switching, JoinState.Joined,
            ),
            join(steps),
        )
    }

    @Test
    fun `a server that doesn't let this phone in isn't asked again and again`() = runBlocking<Unit> {
        val steps = Steps(asks = listOf(AccessDeniedException("the Git server doesn't know this device yet")))
        assertEquals(listOf(JoinState.Asking(), JoinState.NotLetIn("the Git server doesn't know this device yet")), join(steps))
        assertEquals(listOf("ask", "stop"), steps.calls)
    }

    @Test
    fun `nobody types the number`() = runBlocking<Unit> {
        val steps = Steps(checks = listOf(answered))
        // The number goes with the code, and the last message gets another minute.
        assertEquals(
            listOf(
                JoinState.Asking(), JoinState.Waiting(), JoinState.ShowNumber("123456"), JoinState.Waiting(),
                JoinState.TooLate,
            ),
            join(steps),
        )
        assertTrue(clock > CODE_LASTS_MS)
        assertEquals("stop", steps.calls.last())
    }

    @Test
    fun `an old code isn't used`() = runBlocking<Unit> {
        clock = CODE_LASTS_MS
        val steps = Steps()
        assertEquals(JoinState.TooLate, join(steps).last())
        assertEquals(listOf("stop"), steps.calls)
    }

    @Test
    fun `what can't pass ends it at once`() = runBlocking<Unit> {
        val steps = Steps(asks = listOf(ConflictException("conflict: another server")))
        assertEquals(JoinState.Failed("another server"), join(steps).last())
        assertEquals(listOf("ask", "stop"), steps.calls)
    }

    @Test
    fun `a Home that can't replace this phone's own goes again`() = runBlocking<Unit> {
        val refused = ConflictException("files Holder doesn't know")
        val steps = Steps(use = refused)
        assertEquals(JoinState.Failed("files Holder doesn't know"), join(steps).last())
        assertEquals("remove home", steps.calls.last())
        // One that was here before stays.
        val kept = Steps(use = refused, here = setOf("own", "home"))
        join(kept)
        assertFalse("remove home" in kept.calls)
    }

    @Test
    fun `cancelling takes away a Home whose cards don't come, and leaving doesn't`() {
        for (why in listOf(JoiningGivenUp(), CancellationException("left"))) {
            // Also one that an earlier try left behind.
            val steps = Steps(fetches = listOf(IOException("no network")), here = setOf("own", "home"))
            assertThrows(CancellationException::class.java) {
                runBlocking { join(steps) { if ("fetch" in steps.calls) throw why } }
            }
            assertEquals(why is JoiningGivenUp, "remove home" in steps.calls)
        }
    }

    @Test
    fun `nothing goes on after a cancel`() = runBlocking<Unit> {
        for (name in listOf("ask", "check", "fetch")) {
            val off = listOf(IOException("no network"))
            val steps = when (name) {
                "ask" -> Steps(asks = off)
                "check" -> Steps(checks = listOf(joined)) // Home arrives just then.
                else -> Steps(fetches = off)
            }
            val seen = mutableListOf<JoinState>()
            val job = launch(start = CoroutineStart.LAZY) {
                joinMyHome("code", "Pixel", 0, steps, { clock }, {}, {}) { seen += it }
            }
            // As when the person taps Cancel while it runs.
            steps.during = { if (it == name) job.cancel(JoiningGivenUp()) }
            job.join()
            val last = when (name) { "ask" -> JoinState.Asking(); "check" -> JoinState.Waiting(); else -> JoinState.Fetching() }
            assertEquals(last, seen.last())
            assertEquals(name != "ask", "remove home" in steps.calls)
        }
    }

    @Test
    fun `a Home that can't be removed again is told`() {
        val steps = Steps(fetches = listOf(IOException("no network"))).apply { remove = IOException("no keyring") }
        val seen = mutableListOf<JoinState>()
        assertThrows(CancellationException::class.java) {
            runBlocking {
                joinMyHome("code", "Pixel", 0, steps, { clock }, { if ("fetch" in steps.calls) throw JoiningGivenUp() }, {}) { seen += it }
            }
        }
        assertEquals(JoinState.NotRemoved("no keyring"), seen.last())
    }

    @Test
    fun `a Home that can't be opened goes again`() = runBlocking<Unit> {
        val steps = Steps(fetches = listOf(DataCorruptedException("not Home's key")))
        assertEquals(JoinState.Failed("not Home's key"), join(steps).last())
        assertEquals("remove home", steps.calls.last())
    }

    @Test
    fun `a phone with cards of its own only goes on once the computer said it was added`() = runBlocking<Unit> {
        val steps = Steps(checks = listOf(answered, asking))
        assertEquals(
            listOf(
                JoinState.Asking(), JoinState.Waiting(), JoinState.ShowNumber("123456"), JoinState.WasItAdded, JoinState.Fetching(),
                JoinState.Switching, JoinState.Joined,
            ),
            join(steps, wasAdded = {
                assertFalse("confirmed" in steps.calls)
                clock += CODE_LASTS_MS // Taking long over it is fine.
            }),
        )
        assertEquals("use home", steps.calls.last())

        clock = 0
        val stopped = Steps(checks = listOf(asking))
        assertThrows(CancellationException::class.java) {
            runBlocking { join(stopped, wasAdded = { throw CancellationException("no") }) }
        }
        assertEquals(listOf("ask", "check", "stop"), stopped.calls)
    }

    @Test
    fun `leaving forgets the attempt`() = runBlocking<Unit> {
        val steps = Steps(checks = listOf(answered))
        assertThrows(CancellationException::class.java) {
            runBlocking { join(steps) { throw CancellationException("left") } }
        }
        assertEquals(1, steps.calls.count { it == "check" })
        assertEquals("stop", steps.calls.last())
    }

    private companion object {
        val answered = HomeJoinProgress(number = "123456", needsConfirming = false)
        val asking = HomeJoinProgress(number = "123456", needsConfirming = true)
        val joined = HomeJoinProgress(number = "123456", needsConfirming = false, project = Project(
            projectId = "home", name = "Home", rootPath = "/home", privacyMode = ProjectPrivacyMode.ENCRYPTED_GIT,
            createdAt = 1, updatedAt = 1, isHome = false, canBeShared = false,
        ))
    }
}
