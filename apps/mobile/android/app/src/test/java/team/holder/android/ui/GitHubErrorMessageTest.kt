package team.holder.android.ui

import java.io.IOException
import javax.net.ssl.SSLHandshakeException
import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.git.github.GitHubError

class GitHubErrorMessageTest {
    @Test
    fun relayAndTransientConnectFailuresHaveAccurateActions() {
        assertEquals(
            "GitHub sign-in service is unavailable -- try again",
            githubErrorMessage(GitHubError.RelayUnavailable),
        )
        assertEquals(
            "GitHub is busy with another request -- try again",
            githubErrorMessage(GitHubError.ConnectInterrupted(GitHubError.ConnectInterrupted.Reason.RequestsBusy)),
        )
        assertEquals(
            "GitHub sign-in changed while it was being checked -- try again",
            githubErrorMessage(GitHubError.ConnectInterrupted(GitHubError.ConnectInterrupted.Reason.CredentialChanging)),
        )
        assertEquals(
            "Signing in to GitHub took too long, so it didn't count. Try again.",
            githubErrorMessage(GitHubError.ConnectInterrupted(GitHubError.ConnectInterrupted.Reason.TookTooLong)),
        )
    }

    @Test
    fun networkErrorsDoNotExposeTransportDiagnostics() {
        for (cause in listOf(
            IOException("request failed: refresh_token=secret"),
            SSLHandshakeException("certificate diagnostic: private-host.example"),
            IOException(),
        )) {
            assertEquals(
                "Could not reach GitHub -- check your connection and try again",
                githubErrorMessage(GitHubError.NetworkError(cause)),
            )
        }
    }
}
