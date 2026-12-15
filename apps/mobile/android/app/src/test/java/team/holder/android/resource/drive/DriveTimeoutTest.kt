package team.holder.android.resource.drive

import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class DriveTimeoutTest {
    @Test
    fun anUnansweredRequestBecomesAnError() {
        val error = assertThrows(GoogleDriveAuthException::class.java) {
            runBlocking { withinDriveTimeout(timeoutMs = 50) { awaitCancellation() } }
        }
        assertEquals("Google Drive didn't respond. Try again later.", error.message)
    }

    @Test
    fun anAnsweredRequestPassesThrough() {
        assertEquals("token", runBlocking { withinDriveTimeout(timeoutMs = 5_000) { "token" } })
    }
}
