package team.holder.android.resource.drive

import com.google.android.gms.common.api.ApiException
import java.io.IOException
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.ensureActive
import okhttp3.OkHttpClient

/**
 * What to tell the user when connecting Google Drive fails. Fixed wording with numeric codes
 * only: Google's messages and Drive's response bodies can hold folder names and accounts.
 */
internal fun driveConnectFailureText(failure: Throwable): String = when (failure) {
    // Holder's own wording, never Google's.
    is GoogleDriveAuthException -> failure.message ?: CONNECT_FAILED
    is ApiException -> "Google Drive didn't connect (status ${failure.statusCode}). Try again."
    is DriveApiException -> "Google Drive returned an error (HTTP ${failure.httpStatusCode}). Try again."
    is IOException -> "Couldn't reach Google Drive. Check your connection."
    else -> CONNECT_FAILED
}

/** The same failure for the always-on log: its kind and codes, never its message. */
internal fun driveFailureSummary(failure: Throwable): String = when (failure) {
    is ApiException -> "${failure.javaClass.simpleName} status ${failure.statusCode}"
    is DriveApiException -> "${failure.javaClass.simpleName} HTTP ${failure.httpStatusCode}"
    else -> failure.javaClass.simpleName
}

private const val CONNECT_FAILED = "Couldn't connect to Google Drive."

/**
 * Runs blocking Drive [work] made with [client]. If the coroutine is cancelled, the calls in
 * flight are cancelled too, rather than running on after the user pressed Cancel. Nothing starts
 * once the coroutine is cancelled.
 */
internal suspend fun <T> cancellableDriveCalls(client: OkHttpClient, work: () -> T): T = coroutineScope {
    val running = async(Dispatchers.IO) {
        try {
            work()
        } catch (failure: IOException) {
            // A call cancelled below fails with an IOException: report the cancellation instead,
            // so a Cancel isn't mistaken for a network failure.
            ensureActive()
            throw failure
        }
    }
    try {
        running.await()
    } catch (cancelled: CancellationException) {
        // Includes calls made with execute(), which cancelling the coroutine can't interrupt.
        client.dispatcher.cancelAll()
        throw cancelled
    }
}
