package team.holder.android.resource.drive

import com.google.android.gms.common.api.ApiException
import com.google.android.gms.common.api.Status
import java.io.IOException
import java.net.ServerSocket
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import okhttp3.OkHttpClient
import okhttp3.Request
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class DriveFailuresTest {
    private val secret = "Holder/Resources owner@example.com"

    @Test
    fun theUserSeesFixedWordingWithCodesOnly() {
        val texts = listOf(
            driveConnectFailureText(ApiException(Status(16, secret))),
            driveConnectFailureText(DriveApiException(403, secret)),
            driveConnectFailureText(IOException(secret)),
            driveConnectFailureText(IllegalStateException(secret)),
        )
        assertEquals(
            listOf(
                "Google Drive didn't connect (status 16). Try again.",
                "Google Drive returned an error (HTTP 403). Try again.",
                "Couldn't reach Google Drive. Check your connection.",
                "Couldn't connect to Google Drive.",
            ),
            texts,
        )
        assertEquals("Google Drive didn't connect. Try again.", driveConnectFailureText(GoogleDriveAuthException("Google Drive didn't connect. Try again.")))
    }

    @Test
    fun theLogGetsTheKindAndCodesOnly() {
        val summaries = listOf(
            driveFailureSummary(ApiException(Status(16, secret))),
            driveFailureSummary(DriveApiException(403, secret)),
            driveFailureSummary(IOException(secret)),
        )
        assertEquals(listOf("ApiException status 16", "DriveApiException HTTP 403", "IOException"), summaries)
        summaries.forEach { assertFalse(it.contains("example.com")) }
    }

    @Test
    fun cancellingStopsADriveCallInFlight() {
        // A server that accepts the connection and never answers, as a stalled Drive would.
        ServerSocket(0).use { server ->
            val client = OkHttpClient.Builder().readTimeout(60, TimeUnit.SECONDS).build()
            val request = Request.Builder().url("http://127.0.0.1:${server.localPort}/").build()
            var finished = false
            val started = System.nanoTime()
            assertThrows(TimeoutCancellationException::class.java) {
                runBlocking(Dispatchers.Default) {
                    withTimeout(500) {
                        cancellableDriveCalls(client) { client.newCall(request).execute().close() }
                        finished = true
                    }
                }
            }
            assertFalse(finished)
            assertTrue("took ${(System.nanoTime() - started) / 1_000_000} ms", System.nanoTime() - started < TimeUnit.SECONDS.toNanos(10))
        }
    }
}
