package team.holder.android.resource

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.ActivityResult
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import android.util.Log
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import java.io.File
import java.util.UUID
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import team.holder.android.HolderLog
import team.holder.android.resource.drive.DRIVE_AUTH_LOG
import team.holder.android.resource.drive.driveConnectFailureText
import team.holder.android.resource.drive.driveFailureSummary
import team.holder.android.resource.drive.GoogleDriveAuthException
import team.holder.android.resource.drive.GoogleDriveConnection

/**
 * Creates a fresh, empty file under the `captures/` cache subdirectory (see
 * `res/xml/file_paths.xml`) and returns a FileProvider `content://` URI for it -- the
 * destination [ActivityResultContracts.TakePicture] needs upfront, since (unlike the
 * gallery/file pickers) the system camera app writes into a URI the caller supplies rather
 * than returning one of its own. The returned URI plugs into [AttachFlowState.attach] exactly
 * like a picked photo or file URI does.
 */
fun createCameraCaptureUri(context: Context): Uri {
    val dir = File(context.cacheDir, "captures").apply { mkdirs() }
    val file = File(dir, "capture-${UUID.randomUUID()}.jpg")
    return FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
}

/**
 * Holds the state behind attaching a picked file to a card -- shared by [team.holder.android.ui.screens.CardEditScreen]
 * (which inserts the returned Markdown reference into the body) and
 * [team.holder.android.ui.screens.ResourcesScreen] (which discards it, since attaching a
 * structural link is the whole point there; see [attachPickedFile]'s doc comment). Both need
 * the same Drive-not-connected recovery: stash the picked [Uri], prompt to connect, and retry
 * the same attach on success rather than sending the user back through the picker.
 */
class AttachFlowState internal constructor(
    private val context: Context,
    private val scope: CoroutineScope,
    private val projectId: String,
    private val cardId: String,
    private val requestConsent: suspend (IntentSenderRequest) -> ActivityResult,
    private val onAttached: (markdown: String) -> Unit,
) {
    var attaching by mutableStateOf(false)
        private set
    var attachError by mutableStateOf<String?>(null)
        private set
    /** Why the last connect failed, shown in the prompt so asking again makes sense. */
    var connectError by mutableStateOf<String?>(null)
        private set
    var pendingConnectUri by mutableStateOf<Uri?>(null)
        private set
    /** True while waiting for Google: Cancel and Back stop it. */
    var connecting by mutableStateOf(false)
        private set
    private var connection: Job? = null

    private suspend fun performAttach(uri: Uri) {
        attachError = null
        val result = runCatching { attachPickedFile(context, projectId, cardId, uri) }
        result.fold(
            onSuccess = { markdown ->
                pendingConnectUri = null
                onAttached(markdown)
            },
            onFailure = { failure ->
                if (failure is GoogleDriveAuthException) {
                    pendingConnectUri = uri
                } else {
                    attachError = failure.message ?: failure::class.java.simpleName
                }
            },
        )
    }

    fun attach(uri: Uri) {
        attaching = true
        scope.launch {
            performAttach(uri)
            attaching = false
        }
    }

    fun connectAndRetry() {
        val uri = pendingConnectUri ?: return
        attaching = true
        connecting = true
        connectError = null
        connection = scope.launch {
            try {
                val connected = try {
                    GoogleDriveConnection.connect(context, requestConsent)
                    true
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (failure: Exception) {
                    Log.w(DRIVE_AUTH_LOG, "Connecting Google Drive failed: ${driveFailureSummary(failure)}")
                    HolderLog.detail(context, DRIVE_AUTH_LOG, { "Connecting Google Drive failed" }, failure)
                    connectError = driveConnectFailureText(failure)
                    false
                } finally {
                    connecting = false
                }
                if (connected) {
                    // Connected: the attach button's spinner shows the upload from here.
                    pendingConnectUri = null
                    performAttach(uri)
                }
            } finally {
                attaching = false
                connection = null
            }
        }
    }

    /** Closes the prompt. While waiting for Google, this stops waiting; once the file is being
     * attached, it can't be stopped. */
    fun dismissConnectPrompt() {
        if (connecting) {
            connection?.cancel()
            pendingConnectUri = null
        } else if (!attaching) {
            pendingConnectUri = null
        }
        connectError = null
    }
}

@Composable
fun rememberAttachFlow(
    projectId: String,
    cardId: String,
    onAttached: (markdown: String) -> Unit,
): AttachFlowState {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var pendingConsent by remember { mutableStateOf<CompletableDeferred<ActivityResult>?>(null) }
    val consentLauncher = rememberLauncherForActivityResult(ActivityResultContracts.StartIntentSenderForResult()) { result ->
        pendingConsent?.complete(result)
        pendingConsent = null
    }
    return remember(projectId, cardId) {
        AttachFlowState(
            context = context,
            scope = scope,
            projectId = projectId,
            cardId = cardId,
            requestConsent = { request ->
                val deferred = CompletableDeferred<ActivityResult>()
                pendingConsent = deferred
                consentLauncher.launch(request)
                deferred.await()
            },
            onAttached = onAttached,
        )
    }
}

/** The "Connect Google Drive?" prompt for [state], shown whenever an attach attempt fails
 * because Drive isn't connected yet. A no-op composable when there's nothing pending. */
@Composable
fun AttachFlowConnectDialog(state: AttachFlowState) {
    if (state.pendingConnectUri != null) {
        AlertDialog(
            onDismissRequest = { state.dismissConnectPrompt() },
            title = { Text("Connect Google Drive?") },
            text = {
                Column {
                    Text("Attaching a file stores it in your own Google Drive.")
                    state.connectError?.let { error ->
                        Text(error, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 8.dp))
                    }
                }
            },
            confirmButton = {
                TextButton(enabled = !state.attaching, onClick = state::connectAndRetry) {
                    Text(if (state.connectError != null) "Try again" else "Connect")
                }
            },
            dismissButton = {
                TextButton(enabled = state.connecting || !state.attaching, onClick = state::dismissConnectPrompt) { Text("Cancel") }
            },
        )
    }
}
