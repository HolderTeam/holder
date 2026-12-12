package team.holder.android.ui.screens

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.CancellationException
import team.holder.android.resource.recognizeImageAttachment

@Composable
internal fun AttachmentTextDialog(
    projectId: String,
    resourceId: String,
    onInsert: (String) -> Unit,
    onDismiss: () -> Unit,
) {
    val context = LocalContext.current
    var text by remember(projectId, resourceId) { mutableStateOf<String?>(null) }
    var error by remember(projectId, resourceId) { mutableStateOf<String?>(null) }
    LaunchedEffect(projectId, resourceId) {
        try {
            text = recognizeImageAttachment(context, projectId, resourceId).trim()
            if (text.isNullOrEmpty()) error = "No text was found in this image."
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (_: Exception) {
            error = "Couldn't extract text. Check that the image is available and try again."
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Extract text") },
        text = {
            val failure = error
            val result = text
            when {
                failure != null -> Text(failure)
                result == null -> CircularProgressIndicator()
                else -> OutlinedTextField(
                    value = result,
                    onValueChange = { text = it },
                    label = { Text("Recognized text") },
                    minLines = 3,
                    maxLines = 8,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        },
        confirmButton = {
            if (error == null && text != null) {
                TextButton(enabled = !text.isNullOrBlank(), onClick = { text?.trim()?.let(onInsert) }) {
                    Text("Add to card")
                }
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}
