package team.holder.android.git

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.HolderProject

class DeviceKeyApprovalTest {
    private val key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHUP0KvOAQRRega6Ml0FUjrLaK2m3A4BQMR0GIwZUvNj"
    private val notes = HolderProject("p1", "Notes", "git@github.com:alice/holder-notes-p1.git", "encrypted_git")
    private val local = HolderProject("p2", "Local", null, "plain")
    private val gitlab = HolderProject("p3", "Elsewhere", "ssh://git@gitlab.com/alice/x.git", "plain")

    @Test
    fun aRequestGoesToTheProjectSyncingWithItsRepository() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "Alice/Holder-Notes-p1")

        assertEquals(
            DeviceKeyApproval.Add(notes, "alice", "holder-notes-p1"),
            DeviceKeyApproval.forRequest(request, listOf(local, gitlab, notes)),
        )
    }

    @Test
    fun aRequestForARepositoryNotHereOrForNoneCantBeAdded() {
        assertEquals(
            DeviceKeyApproval.NotHere("bob/other"),
            DeviceKeyApproval.forRequest(DeviceKeyRequest(key, repository = "bob/other"), listOf(notes, local)),
        )
        assertEquals(DeviceKeyApproval.NoRepository, DeviceKeyApproval.forRequest(DeviceKeyRequest(key), listOf(notes)))
    }

    @Test
    fun aRequestFileIsNamedAfterItsProjectAndDevice() {
        assertEquals("Pixel 6-key-request.hdk", DeviceKeyRequest(key, deviceName = "Pixel 6").fileName())
        assertEquals("device-key-request.hdk", DeviceKeyRequest(key).fileName())
        // One device's requests for several projects are told apart by the project's name.
        assertEquals("Notes-Pixel 6-key-request.hdk", DeviceKeyRequest(key, deviceName = "Pixel 6").fileName("Notes"))
    }
}
