package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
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
}
