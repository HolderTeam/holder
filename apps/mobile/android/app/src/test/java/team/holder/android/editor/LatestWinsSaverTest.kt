package team.holder.android.editor

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.yield
import org.junit.Assert.assertEquals
import org.junit.Test

class LatestWinsSaverTest {
    @Test
    fun writesNeverOverlapAndTheNewestLandsLast() = runBlocking {
        val gates = mutableMapOf<String, CompletableDeferred<Unit>>()
        val written = mutableListOf<String>()
        var inFlight = 0
        var maxInFlight = 0
        val saver = LatestWinsSaver<String, Unit>(
            scope = this,
            write = { body ->
                inFlight++
                maxInFlight = maxOf(maxInFlight, inFlight)
                // The first write is slow: in the race, it would have landed after the second.
                gates.getOrPut(body) { CompletableDeferred() }.await()
                written += body
                inFlight--
            },
            onResult = { _, _, _ -> },
        )
        gates["one tick"] = CompletableDeferred()
        gates["two ticks"] = CompletableDeferred<Unit>().apply { complete(Unit) }
        gates["three ticks"] = CompletableDeferred<Unit>().apply { complete(Unit) }

        saver.submit("one tick")
        yield()
        saver.submit("two ticks")
        saver.submit("three ticks")
        gates.getValue("one tick").complete(Unit)
        repeat(10) { yield() }

        assertEquals(1, maxInFlight)
        // "two ticks" collapsed into the newer "three ticks", which landed last.
        assertEquals(listOf("one tick", "three ticks"), written)
    }

    @Test
    fun aFailureReportsWhetherSomethingNewerIsWaiting() = runBlocking {
        val results = mutableListOf<Triple<String, Boolean, Boolean>>()
        val firstGate = CompletableDeferred<Unit>()
        val saver = LatestWinsSaver<String, Unit>(
            scope = this,
            write = { body ->
                if (body == "a") { firstGate.await(); error("disk full") }
            },
            onResult = { value, result, newer -> results += Triple(value, result.isSuccess, newer) },
        )
        saver.submit("a")
        yield()
        saver.submit("b")
        firstGate.complete(Unit)
        repeat(10) { yield() }
        assertEquals(listOf(Triple("a", false, true), Triple("b", true, false)), results)
    }
}
