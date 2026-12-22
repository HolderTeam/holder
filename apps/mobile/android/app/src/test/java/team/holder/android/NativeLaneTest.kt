package team.holder.android

import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeLaneTest {
    @Test
    fun aRunningCallStaysCountedWhenItsCallerStopsWaiting() {
        val lane = NativeLane("test").apply { attach(1L) }
        val started = CountDownLatch(1)
        val release = CountDownLatch(1)
        val caller = Thread {
            runCatching {
                lane.callWithoutChange {
                    started.countDown()
                    release.await()
                }
            }
        }
        caller.start()
        assertTrue(started.await(5, TimeUnit.SECONDS))
        caller.interrupt()
        caller.join(5_000)
        assertFalse(caller.isAlive)
        // The caller has gone, but the call still runs on the lane.
        assertTrue(lane.busy)
        assertFalse(lane.awaitIdle(50))
        release.countDown()
        assertTrue(lane.awaitIdle(5_000))
        assertFalse(lane.busy)
    }

    @Test
    fun aQueuedCallWhoseCallerStopsWaitingNeverRunsAndIsNotCounted() {
        val lane = NativeLane("test").apply { attach(1L) }
        val started = CountDownLatch(1)
        val release = CountDownLatch(1)
        val first = Thread { lane.callWithoutChange { started.countDown(); release.await() } }
        first.start()
        assertTrue(started.await(5, TimeUnit.SECONDS))
        var ran = false
        val queued = Thread { runCatching { lane.callWithoutChange { ran = true } } }
        queued.start()
        Thread.sleep(100) // Queued behind the first.
        queued.interrupt()
        queued.join(5_000)
        release.countDown()
        first.join(5_000)
        assertTrue(lane.awaitIdle(5_000))
        assertFalse(ran)
    }

    @Test
    fun anIdleLaneIsIdleAtOnce() {
        val lane = NativeLane("test").apply { attach(1L) }
        assertFalse(lane.busy)
        assertTrue(lane.awaitIdle(0))
        lane.callWithoutChange { }
        assertFalse(lane.busy)
    }
}
