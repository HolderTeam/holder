package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ProjectDevice

class PendingDeviceRecordsTest {
    private val requested = ProjectDevice(
        deployKeyId = 172246269,
        keyFingerprint = "SHA256:abc",
        deviceName = "Pixel 6",
        hostUserId = 945574,
        hostLogin = "bob",
        requestNumber = 11,
        addedAt = 1_765_000_000,
        addedBy = "alice",
    )

    @Test
    fun `a queued device reads back with every field and its repository`() {
        val records = listOf(
            PendingDeviceRecord("alice/family", requested.copy(repository = "alice/family")),
            PendingDeviceRecord("alice/family", ProjectDevice(deployKeyId = 5, keyFingerprint = "SHA256:pasted", repository = "alice/family", addedAt = 10)),
        )
        assertEquals(records, PendingDeviceRecords.decode(PendingDeviceRecords.encode(records)))
    }

    @Test
    fun `nothing queued, or a queue that doesn't read back, is empty`() {
        assertTrue(PendingDeviceRecords.decode(null).isEmpty())
        assertTrue(PendingDeviceRecords.decode("{not json").isEmpty())
    }

    @Test
    fun `the same key queued again keeps the requester and the earlier time`() {
        val pasted = ProjectDevice(deployKeyId = 172246269, keyFingerprint = "SHA256:abc", addedAt = 1_765_009_999, addedBy = "carol")
        val merged = PendingDeviceRecords.merge(requested, pasted)
        assertEquals(945574L, merged.hostUserId)
        assertEquals("bob", merged.hostLogin)
        assertEquals(11, merged.requestNumber)
        assertEquals("Pixel 6", merged.deviceName)
        assertEquals("carol", merged.addedBy)
        assertEquals(1_765_000_000L, merged.addedAt)
    }

    @Test
    fun `a queued device reaches the project with its repository`() {
        val records = listOf(PendingDeviceRecord("alice/family", requested))
        assertEquals("alice/family", PendingDeviceRecords.decode(PendingDeviceRecords.encode(records)).single().device.repository)
    }
}
