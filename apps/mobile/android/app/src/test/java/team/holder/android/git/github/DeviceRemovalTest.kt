package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ProjectDevice
import team.holder.android.git.keyFingerprint
import team.holder.android.sync.LostDeviceCheck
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
        assertEquals(945574L, GitHubNames.keyTitleUserId("Holder — family — Pixel 6 (zeth, #945574)"))
        // A device name can say anything; the owner's Holder added the end.
        assertEquals(null, GitHubNames.keyTitleUserId("Holder — family — Phone (carol, #1) (zeth)"))
        assertEquals(null, GitHubNames.keyTitleUserId("Holder — family — Pixel 6 (zeth)"))
        assertEquals(null, GitHubNames.keyTitleUserId("Holder — family"))
        // Only titles shaped as approval writes them.
        assertEquals(null, GitHubNames.keyTitleUserId("External CI key (fixture, #42)"))
        assertEquals(null, GitHubNames.keyTitleUserId("Holder deploy (fixture, #42)"))
    }

    @Test
    fun `a recorded repository is used only as exactly an owner and a name`() {
        assertEquals("alice" to "family.notes", GitHubNames.repositoryName("alice/family.notes"))
        for (bad in listOf("alice/../bob", "alice/..", "alice/.", "alice", "alice/family/keys", "../alice/family", "alice/fam ily", "alice/family?x=1")) {
            assertEquals(bad, null, GitHubNames.repositoryName(bad))
        }
        assertEquals(null, GitHubConnection.deviceRepository(device.copy(repository = "alice/../bob"), "alice/family"))
        assertEquals("alice/family", GitHubConnection.deviceRepository(device, "alice/family"))
    }

    @Test
    fun `a check for lost devices is due once its interval has passed, or the clock went back`() {
        assertTrue(LostDeviceCheck.isDue(now = 1_000, last = 0, intervalMs = 1_000))
        assertFalse(LostDeviceCheck.isDue(now = 999, last = 0, intervalMs = 1_000))
        assertTrue(LostDeviceCheck.isDue(now = 0, last = 5_000, intervalMs = 1_000))
    }

    @Test
    fun `a key's fingerprint is shown as ssh-keygen and GitHub show it`() {
        assertEquals(
            "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8",
            keyFingerprint("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf comment"),
        )
    }

    @Test
    fun `only admin and write can push`() {
        for ((permission, can) in listOf("admin" to true, "write" to true, "read" to false, "none" to false, null to false)) {
            assertEquals(permission, can, GitHubNames.canPush(permission))
        }
    }
}
