package team.holder.android

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class OpenedFileTest {
    private fun message(type: String, payload: String = "{}") =
        """{"format": "holder-message", "version": 1, "id": "m1", "type": "$type", "created_at": 1, "payload": $payload}"""

    @Test
    fun aMessageIsSortedByTheTypeItDeclares() {
        val key = message("recovery.key")
        val request = message("device.request")

        assertEquals(OpenedFile.RecoveryKey(key), OpenedFile.of(key))
        assertEquals(OpenedFile.DeviceRequest(request), OpenedFile.of(request))
    }

    @Test
    fun anUnknownKindOfMessageAsksForANewerHolder() {
        val refused = OpenedFile.of(message("card.share")) as OpenedFile.Refused
        assertTrue(refused.reason.contains("Update Holder"))
    }

    @Test
    fun anythingElseIsNotAMessage_theOldFilesIncluded() {
        val oldRecoveryKey = """{"version": 1, "kdf": {"name": "pbkdf2-sha256"}, "cipher": {"name": "aes-256-gcm"}}"""
        for (text in listOf(
            oldRecoveryKey,
            "Holder device key request\nKey: ssh-ed25519 AAAA",
            "Dear Alice",
            "{}",
            """{"format": 1}""",
        )) {
            assertEquals(text, OpenedFile.NotAMessage, OpenedFile.of(text))
        }
    }

    @Test
    fun aPlainProjectsFileIsToldByItsPayload() {
        assertTrue(OpenedFile.isPlainProjectFile(message("recovery.key", """{"plain_project": {"project_id": "p"}}""")))
        assertFalse(OpenedFile.isPlainProjectFile(message("recovery.key", """{"cipher": {}}""")))
        assertFalse(OpenedFile.isPlainProjectFile("not json"))
    }

    @Test
    fun aDamagedMessageIsRefused_neverTakenForPlainText() {
        val request = message(
            "device.request",
            """{"public_key": "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl", "repository": "alice/notes"}""",
        )
        for (damaged in listOf(request.dropLast(1), request.take(request.length / 2 + 40))) {
            val refused = OpenedFile.of(damaged) as OpenedFile.Refused
            assertTrue(refused.reason.contains("damaged"))
        }
    }
}
