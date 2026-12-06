package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ProjectDevice

class PendingDeviceRecordsTest {
    @Test
    fun `a queued device reads back with every field`() {
        val devices = listOf(
            ProjectDevice(
                deployKeyId = 172246269,
                keyFingerprint = "SHA256:abc",
                deviceName = "Pixel 6",
                hostUserId = 945574,
                hostLogin = "bob",
                requestNumber = 11,
                addedAt = 1_765_000_000,
                addedBy = "alice",
            ),
            ProjectDevice(deployKeyId = 5, keyFingerprint = "SHA256:pasted", addedAt = 10),
        )
        assertEquals(devices, PendingDeviceRecords.decode(PendingDeviceRecords.encode(devices)))
    }

    @Test
    fun `nothing queued, or a queue that doesn't read back, is empty`() {
        assertTrue(PendingDeviceRecords.decode(null).isEmpty())
        assertTrue(PendingDeviceRecords.decode("{not json").isEmpty())
    }
}
