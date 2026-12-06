package team.holder.android.ui

import org.junit.Assert.assertEquals
import org.junit.Test

class AddedCheckTest {
    @Test
    fun onlyGitHubRefusingTheDeviceMeansItWasntAdded() {
        assertEquals(AddedCheck.Synced, addedCheck(succeeded = true, error = null))
        // As seen on a Pixel 6 when the issue was closed without the key being added.
        assertEquals(
            AddedCheck.Refused,
            addedCheck(succeeded = false, error = "git_remote_fetch failed (rc=-16): remote rejected authentication"),
        )
    }

    @Test
    fun aLostConnectionLeavesItUnconfirmed() {
        assertEquals(AddedCheck.Unconfirmed, addedCheck(succeeded = false, error = "failed to resolve address for github.com"))
        assertEquals(AddedCheck.Unconfirmed, addedCheck(succeeded = false, error = "connection timed out"))
        assertEquals(AddedCheck.Unconfirmed, addedCheck(succeeded = false, error = null))
    }
}
