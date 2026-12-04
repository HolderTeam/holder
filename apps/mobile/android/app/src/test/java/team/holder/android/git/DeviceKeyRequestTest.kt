package team.holder.android.git

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DeviceKeyRequestTest {
    private val key = "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBO+test/key="

    @Test
    fun aRequestReadsBackAsWritten() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes")

        assertEquals(request, DeviceKeyRequest.parse(request.toText()))
    }

    @Test
    fun aRequestSurvivesBeingQuotedOrReflowedInAMessage() {
        val forwarded = "> Holder device key request\n> Repository: owner/holder-notes\n" +
            ">   Device: Pixel 6  \n> Key: ${key.replace(" ", "   ")}\n> Add this key..."

        assertEquals(
            DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes"),
            DeviceKeyRequest.parse(forwarded),
        )
    }

    @Test
    fun aBareKeyIsARequestWithoutDetailsAndItsCommentIsDropped() {
        assertEquals(DeviceKeyRequest(key), DeviceKeyRequest.parse("$key user@laptop\n"))
        assertEquals(
            DeviceKeyRequest("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIExample"),
            DeviceKeyRequest.parse("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIExample laptop"),
        )
    }

    @Test
    fun textWithoutAPublicKeyIsNotARequest() {
        assertNull(DeviceKeyRequest.parse("Holder device key request\nDevice: Pixel 6\n"))
        assertNull(DeviceKeyRequest.parse("ssh-dss AAAAB3NzaC1kc3MAAACBAP"))
    }

    @Test
    fun theTitleNamesTheDeviceWhenKnown() {
        assertEquals("Holder — notes — Pixel 6", DeviceKeyRequest(key, deviceName = "Pixel 6").titleFor("notes"))
        assertEquals("Holder — notes", DeviceKeyRequest(key).titleFor("notes"))
    }
}
