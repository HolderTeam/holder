package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.GitSyncStatus
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubStatus

class GuidedSetUpTest {
    @Test
    fun `someone not signed in starts by signing in`() {
        assertEquals(GuidedStep.SignIn, guidedStepFor(GitHubStatus.NotConnected))
        assertEquals(GuidedStep.SignIn, guidedStepFor(GitHubStatus.AuthorizationRequired()))
    }

    @Test
    fun `someone signed in but without Holder on their account approves it next`() {
        assertEquals(GuidedStep.Approve, guidedStepFor(GitHubStatus.InstallationRequired("https://github.com/apps/holder")))
    }

    @Test
    fun `someone connected goes straight to making the repository`() {
        assertEquals(GuidedStep.MakeRepository, guidedStepFor(GitHubStatus.Connected("bob", "https://github.com/settings/installations/1")))
    }

    @Test
    fun `a GitHub that couldn't be checked leaves nothing to do but try again`() {
        assertNull(guidedStepFor(GitHubStatus.Unchecked(GitHubError.RelayUnavailable)))
    }

    @Test
    fun `steps run in the order shown`() {
        assertEquals(
            listOf(GuidedStep.SignIn, GuidedStep.Approve, GuidedStep.MakeRepository, GuidedStep.FirstSync),
            GuidedStep.entries.toList(),
        )
    }

    private fun status(pushAt: Long?, pullAt: Long?, error: String? = null) =
        GitSyncStatus(pushAt, pullAt, 0, 0, null, null, error)

    @Test
    fun `a remote saved by a setup stopped before its first push hasn't synced`() {
        assertEquals(false, hasSyncedWithRemote(status(pushAt = null, pullAt = null)))
        // Pulling from the new, empty repository alone puts nothing on it.
        assertEquals(false, hasSyncedWithRemote(status(pushAt = null, pullAt = 100, error = "push failed")))
    }

    @Test
    fun `a remote pushed to has synced, even if a later sync failed`() {
        assertEquals(true, hasSyncedWithRemote(status(pushAt = 100, pullAt = 100)))
        assertEquals(true, hasSyncedWithRemote(status(pushAt = 100, pullAt = 200, error = "offline")))
    }

    @Test
    fun `sync history not yet read is not known`() {
        assertNull(hasSyncedWithRemote(null))
    }

    @Test
    fun `the end of a setup says what losing the phone would mean`() {
        val encrypted = whatIsSafe(encrypted = true)
        assertTrue(encrypted.contains("GitHub can't read them") && encrypted.contains("Export recovery key"))
        assertTrue(whatIsSafe(encrypted = false).contains("isn't encrypted"))
    }
}
