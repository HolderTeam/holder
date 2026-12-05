package team.holder.android

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.git.DeviceKeyRequest

class OpenedFileTest {
    private val key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHUP0KvOAQRRega6Ml0FUjrLaK2m3A4BQMR0GIwZUvNj"
    private val token = """{"version": 1, "kdf": {"name": "pbkdf2-sha256"}, "cipher": {"name": "aes-256-gcm"}}"""

    @Test
    fun aFileIsSortedByItsContents() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "alice/notes")

        assertEquals(OpenedFile.KeyRequest(request), OpenedFile.of(request.toText()))
        assertEquals(OpenedFile.RecoveryToken(token), OpenedFile.of(token))
    }

    @Test
    fun aCutOffRequestIsNotTakenForARecoveryKey() {
        val cutOff = DeviceKeyRequest(key, deviceName = "Pixel 6").toText().replace(key, key.dropLast(12))

        assertEquals(OpenedFile.DamagedKeyRequest, OpenedFile.of(cutOff))
        assertEquals(OpenedFile.DamagedKeyRequest, OpenedFile.of(key.dropLast(12)))
    }

    @Test
    fun anythingElseIsNeither() {
        assertEquals(OpenedFile.Unknown, OpenedFile.of("""{"version": 1}"""))
        assertEquals(OpenedFile.Unknown, OpenedFile.of("Dear Alice, here is a photo"))
    }
}
