package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ProjectDevice
import team.holder.android.ui.screens.deviceDetails

class DeviceRemovalTest {
    private val device = ProjectDevice(deployKeyId = 7, keyFingerprint = "SHA256:abc", hostLogin = "bob", addedAt = 1_765_000_000)

    @Test
    fun `an older record without a repository is taken as the project's`() {
        assertEquals("alice/family", GitHubConnection.deviceRepository(device, "alice/family"))
        assertEquals("alice/old", GitHubConnection.deviceRepository(device.copy(repository = "alice/old"), "alice/family"))
    }

    @Test
    fun `details name the requester, and the repository only when it's another`() {
        val here = deviceDetails(device.copy(repository = "Alice/Family"), "alice/family")
        assertTrue(here, here.startsWith("For bob, added ") && !here.contains(", on "))
        val elsewhere = deviceDetails(device.copy(repository = "alice/old", hostLogin = null), "alice/family")
        assertTrue(elsewhere, elsewhere.startsWith("Added by hand on ") && elsewhere.endsWith(", on alice/old"))
    }

    @Test
    fun `a key's title names its account by ID, only at the end`() {
        val title = DeviceRequests.keyTitle("Holder — family — Pixel 6", "zeth", 945574)
        assertEquals("Holder — family — Pixel 6 (zeth, #945574)", title)
        assertEquals(945574L, DeviceRequests.keyTitleUserId(title))
        // A device name can say anything; the owner's Holder adds the end.
        assertEquals(null, DeviceRequests.keyTitleUserId("Holder — family — Phone (carol, #1) (zeth)"))
        assertEquals(null, DeviceRequests.keyTitleUserId("Holder — family — Pixel 6 (zeth)"))
        assertEquals(null, DeviceRequests.keyTitleUserId("Holder — family"))
        // Only titles shaped as approval writes them.
        assertEquals(null, DeviceRequests.keyTitleUserId("External CI key (fixture, #42)"))
        assertEquals(null, DeviceRequests.keyTitleUserId("Holder deploy (fixture, #42)"))
    }

    @Test
    fun `a pasted request's device name can't pass for an account`() {
        val key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf"
        val request = team.holder.android.git.DeviceKeyRequest(key, "Phone (fixture, #42)", null)
        // As the manual path titles it.
        assertEquals(null, DeviceRequests.keyTitleUserId(request.titleFor("family")))
        // As approval titles it: only Holder's suffix counts.
        assertEquals(945574L, DeviceRequests.keyTitleUserId(DeviceRequests.keyTitle(request.titleFor("family"), "zeth", 945574)))
    }

    @Test
    fun `a recorded repository is used only as exactly an owner and a name`() {
        assertEquals("alice" to "family.notes", DeviceRequests.repositoryName("alice/family.notes"))
        for (bad in listOf("alice/../bob", "alice/..", "alice/.", "alice", "alice/family/keys", "../alice/family", "alice/fam ily", "alice/family?x=1")) {
            assertEquals(bad, null, DeviceRequests.repositoryName(bad))
        }
        assertEquals(null, GitHubConnection.deviceRepository(device.copy(repository = "alice/../bob"), "alice/family"))
        assertEquals("alice/family", GitHubConnection.deviceRepository(device, "alice/family"))
    }
}
