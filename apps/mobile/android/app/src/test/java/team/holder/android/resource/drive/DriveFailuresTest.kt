package team.holder.android.resource.drive

import com.google.android.gms.common.api.ApiException
import com.google.android.gms.common.api.Status
import java.io.IOException
import java.net.ServerSocket
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import kotlin.concurrent.thread
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.launch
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
                        cancellableDriveCalls(client) { bound -> bound.newCall(request).execute().close() }
                        finished = true
                    }
                }
            }
            assertFalse(finished)
            assertTrue("took ${(System.nanoTime() - started) / 1_000_000} ms", System.nanoTime() - started < TimeUnit.SECONDS.toNanos(10))
        }
    }

    @Test
    fun aCancelBetweenRequestsStopsTheNextOne() {
        ServerSocket(0).use { server ->
            val requests = AtomicInteger()
            // Answers each request it reads, counting them, over one kept-alive connection.
            thread(isDaemon = true) {
                runCatching {
                    server.accept().use { socket ->
                        val input = socket.getInputStream().bufferedReader()
                        val output = socket.getOutputStream()
                        while (true) {
                            val line = input.readLine() ?: break
                            if (line.isEmpty()) {
                                requests.incrementAndGet()
                                output.write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n".toByteArray())
                                output.flush()
                            }
                        }
                    }
                }
            }
            val client = OkHttpClient()
            val url = "http://127.0.0.1:${server.localPort}/"
            val lookedUp = CountDownLatch(1)
            val cancelled = CountDownLatch(1)
            var created = false
            runBlocking(Dispatchers.Default) {
                val connect = launch {
                    cancellableDriveCalls(client) { bound ->
                        bound.newCall(Request.Builder().url("${url}lookup").build()).execute().close()
                        lookedUp.countDown()
                        // The user presses Cancel between the lookup and the creation.
                        cancelled.await(10, TimeUnit.SECONDS)
                        bound.newCall(Request.Builder().url("${url}create").build()).execute().close()
                        created = true
                    }
                }
                try {
                    // Bounded, so a failed lookup fails the test rather than hanging it.
                    assertTrue("the lookup didn't finish", lookedUp.await(10, TimeUnit.SECONDS))
                    connect.cancel()
                } finally {
                    cancelled.countDown()
                    connect.cancel()
                    connect.join()
                }
            }
            assertFalse(created)
            assertEquals(1, requests.get())
        }
    }
}
