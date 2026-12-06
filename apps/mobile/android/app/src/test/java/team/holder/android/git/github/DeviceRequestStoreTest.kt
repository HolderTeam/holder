package team.holder.android.git.github

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class DeviceRequestStoreTest {
    @Test
    fun aCheckIsDueOnceTheIntervalHasPassed() {
        assertTrue(DeviceRequestStore.isDue(now = 1_000, last = 0, intervalMs = 1_000))
        assertFalse(DeviceRequestStore.isDue(now = 999, last = 0, intervalMs = 1_000))
        assertFalse(DeviceRequestStore.isDue(now = 0, last = 0, intervalMs = 1_000))
    }

    @Test
    fun aClockThatWentBackDoesntBlockChecks() {
        assertTrue(DeviceRequestStore.isDue(now = 0, last = 5_000, intervalMs = 1_000))
    }
}
