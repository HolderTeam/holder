package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.github.DeviceRequestIssue
import team.holder.android.git.github.GitHubError

class DeviceRequestsLineTest {
    private fun issue(number: Int, login: String, device: String?) = DeviceRequestIssue(
        repository = "alice/notes",
        number = number,
        authorId = number.toLong(),
        authorLogin = login,
        request = device?.let { DeviceKeyRequest(publicKeyLine = "ssh-ed25519 AAAA$number", deviceName = it, repository = "alice/notes") },
    )

    @Test
    fun `Sync says who is waiting to add a device, and nothing when no one is`() {
        assertNull(deviceRequestsLine(emptyList()))
        assertEquals("bob asks to add Pixel", deviceRequestsLine(listOf(issue(1, "bob", "Pixel"))))
        assertEquals("bob asks to add a device", deviceRequestsLine(listOf(issue(1, "bob", null))))
        assertEquals("2 devices ask to be added", deviceRequestsLine(listOf(issue(1, "bob", "Pixel"), issue(2, "carol", "Laptop"))))
    }

    @Test
    fun `the requests section tells checking, none waiting and a failure apart`() {
        val error = GitHubError.Unexpected(null, "timeout")
        val describe = { _: GitHubError -> "GitHub didn't answer" }
        assertEquals("Checking…", deviceRequestsNote(null, null, describe))
        assertEquals("None waiting.", deviceRequestsNote(emptyList(), null, describe))
        assertNull(deviceRequestsNote(listOf(issue(1, "bob", "Pixel")), null, describe))
        assertEquals("Couldn't get device requests from GitHub: GitHub didn't answer", deviceRequestsNote(null, error, describe))
        // A failed reload says so above the requests still shown, rather than "None waiting.".
        assertEquals(
            "Couldn't get device requests from GitHub: GitHub didn't answer",
            deviceRequestsNote(listOf(issue(1, "bob", "Pixel")), error, describe),
        )
    }
}
