package team.holder.android.resource.drive

import android.accounts.Account
import android.app.Activity
import android.content.Context
import android.util.Log
import androidx.activity.result.ActivityResult
import androidx.activity.result.IntentSenderRequest
import com.google.android.gms.auth.api.identity.AuthorizationRequest
import com.google.android.gms.auth.api.identity.AuthorizationResult
import com.google.android.gms.auth.api.identity.Identity
import com.google.android.gms.common.api.ApiException
import com.google.android.gms.common.api.Scope
import team.holder.android.HolderLog
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.tasks.await
import kotlinx.coroutines.withTimeout

private const val DRIVE_FILE_SCOPE = "https://www.googleapis.com/auth/drive.file"
// Requested purely so the result can carry back which account was authorized, for Settings'
// "Connected as <email>" -- drive.file alone gives no reason for Google to return any
// profile info at all, and toGoogleSignInAccount() has nothing to read an address from
// without it. Non-sensitive scope, no extra verification tier, no extra consent screen --
// Google presents it alongside drive.file in the same single consent step.
private const val EMAIL_SCOPE = "https://www.googleapis.com/auth/userinfo.email"

/** The one thing Holder keeps locally about a connected Drive account. Never a secret --
 * see [GoogleDriveConnection.connectedAccountEmail] for where it's stored, and
 * [GoogleDriveAuth]'s own doc comment for why no token is stored alongside it. */
data class DriveAuthorization(val accessToken: String, val accountEmail: String?)

class GoogleDriveAuthException(message: String) : Exception(message)

/** How long Play Services may take to answer before Holder gives up. Not Google's consent screen. */
internal const val DRIVE_AUTHORIZATION_TIMEOUT_MS = 30_000L

/**
 * Runs [call], a Play Services request, giving up after [timeoutMs]. Play Services can leave a
 * request unanswered, which would otherwise leave Holder waiting forever.
 */
internal suspend fun <T> withinDriveTimeout(timeoutMs: Long = DRIVE_AUTHORIZATION_TIMEOUT_MS, call: suspend () -> T): T =
    try {
        withTimeout(timeoutMs) { call() }
    } catch (_: TimeoutCancellationException) {
        Log.w(DRIVE_AUTH_LOG, "Play Services didn't answer the authorization request within ${timeoutMs}ms")
        throw GoogleDriveAuthException("Google Drive didn't respond. Try again later.")
    }

/** Logs what Google said, never a token or an account. Kept on the device: nothing is sent. */
internal const val DRIVE_AUTH_LOG = "GoogleDriveAuth"

/**
 * Google Drive OAuth for the narrow `drive.file` scope, via Play Services' Authorization
 * Client -- deliberately *not* Credential Manager, which handles sign-in/identity, not scope
 * authorization; requesting API access to a specific scope is exactly what the Authorization
 * Client is for. The Android OAuth client itself needs no client ID anywhere in this code --
 * Google resolves it from the app's own package name and signing certificate, which is what
 * registering the app in Google Cloud Console (package + SHA-1) was for.
 *
 * There is no refresh token to store, and nothing here writes to
 * [team.holder.android.keyring.AndroidKeyringStore]: once `drive.file` has been granted once,
 * calling [authorize] again transparently returns a fresh short-lived access token via Play
 * Services' own account/session handling -- no server, no manual refresh logic, no token
 * persisted by Holder at all. The only local state Holder keeps is which account is
 * connected (for UI display, and to skip the account picker on later calls) -- an ordinary
 * settings value, not a secret.
 */
object GoogleDriveAuth {
    /**
     * Requests (or silently renews) Drive access. If [accountEmail] is null, or Play
     * Services no longer has a live session for it, the user may be prompted for an account
     * and/or consent -- [resolveConsent] is called with the intent to launch in that case
     * (the caller supplies this via `ActivityResultContracts.StartIntentSenderForResult()`,
     * kept out of this object so it stays Compose/Activity-agnostic). Passing an
     * [accountEmail] that's already connected and still authorized never calls
     * [resolveConsent] at all.
     */
    suspend fun authorize(
        context: Context,
        accountEmail: String?,
        resolveConsent: suspend (IntentSenderRequest) -> ActivityResult,
    ): DriveAuthorization {
        val client = Identity.getAuthorizationClient(context)
        val requestBuilder = AuthorizationRequest.builder()
            .setRequestedScopes(listOf(Scope(DRIVE_FILE_SCOPE), Scope(EMAIL_SCOPE)))
        if (accountEmail != null) requestBuilder.setAccount(Account(accountEmail, "com.google"))

        val initial = try {
            withinDriveTimeout { client.authorize(requestBuilder.build()).await() }
        } catch (failure: ApiException) {
            Log.w(DRIVE_AUTH_LOG, "Authorization request failed: status ${failure.statusCode}")
            HolderLog.detail(context, DRIVE_AUTH_LOG, { "Authorization request failed" }, failure)
            throw failure
        }
        val resolved: AuthorizationResult = if (initial.hasResolution()) {
            val pendingIntent = initial.pendingIntent
                ?: throw GoogleDriveAuthException("Drive authorization needs a resolution but has no pending intent")
            Log.i(DRIVE_AUTH_LOG, "Asking for consent")
            val activityResult = resolveConsent(IntentSenderRequest.Builder(pendingIntent.intentSender).build())
            val data = activityResult.data
            // Google's status, where the result carries one, says why a consent didn't succeed.
            val outcome = try {
                data?.let(client::getAuthorizationResultFromIntent)
            } catch (failure: ApiException) {
                Log.w(DRIVE_AUTH_LOG, "Consent returned result ${activityResult.resultCode}: status ${failure.statusCode}")
                HolderLog.detail(context, DRIVE_AUTH_LOG, { "Consent failed" }, failure)
                throw GoogleDriveAuthException("Google Drive didn't connect (status ${failure.statusCode}). Try again.")
            }
            if (activityResult.resultCode != Activity.RESULT_OK || outcome == null) {
                Log.w(DRIVE_AUTH_LOG, "Consent returned result ${activityResult.resultCode}, data ${data != null}")
                throw GoogleDriveAuthException("Google Drive didn't connect. Try again.")
            }
            Log.i(DRIVE_AUTH_LOG, "Consent granted")
            outcome
        } else {
            initial
        }

        val accessToken = resolved.accessToken ?: run {
            Log.w(DRIVE_AUTH_LOG, "Authorization succeeded without an access token")
            throw GoogleDriveAuthException("Drive authorization did not return an access token")
        }
        // toGoogleSignInAccount() is deprecated, but AuthorizationResult has no non-deprecated
        // way to read back which account was authorized -- it's used here purely for display
        // (Settings' "Connected as <email>"), never for anything security-relevant.
        @Suppress("DEPRECATION")
        val email = resolved.toGoogleSignInAccount()?.email
        return DriveAuthorization(accessToken, email)
    }
}
