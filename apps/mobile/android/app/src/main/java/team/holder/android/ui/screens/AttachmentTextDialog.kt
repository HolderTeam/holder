package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import androidx.navigation.NavController
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import team.holder.android.language.InlineLanguageIdentification

// Owned by the Resources back stack entry, independent of the lazy attachment rows.
internal class AttachmentTextReview : ViewModel() {
    private var recognition: Job? = null
    var open by mutableStateOf(false)
        private set
    var text by mutableStateOf<String?>(null)
    var error by mutableStateOf<String?>(null)
        private set

    fun start(recognize: suspend () -> String) {
        if (open) return
        open = true
        recognition = viewModelScope.launch {
            try {
                text = recognize().trim()
                if (text.isNullOrEmpty()) error = "No text was found in this image."
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                error = "Couldn't extract text. Check that the image is available and try again."
            }
        }
    }

    fun dismiss() {
        recognition?.cancel()
        recognition = null
        open = false
        text = null
        error = null
    }
}

// Only this editor visit can consume the text, including while its card is loading.
internal class PendingAttachmentText : ViewModel() {
    var text by mutableStateOf<String?>(null)
}

internal fun NavController.editWithAttachmentText(projectId: String, cardId: String, text: String) {
    val route = "projects/$projectId/cards/$cardId/edit"
    navigate(route)
    ViewModelProvider(getBackStackEntry(route))[PendingAttachmentText::class.java].text = text
}

@Composable
internal fun AttachmentTextDialog(
    review: AttachmentTextReview,
    onInsert: (String) -> Unit,
) {
    val text = review.text
    val error = review.error
    AlertDialog(
        onDismissRequest = review::dismiss,
        title = { Text("Extract text") },
        text = {
            when {
                error != null -> Text(error)
                text == null -> CircularProgressIndicator()
                else -> Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(
                        value = text,
                        onValueChange = { review.text = it },
                        label = { Text("Recognized text") },
                        minLines = 3,
                        maxLines = 8,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    // Only reachable once ML Kit is allowed: the review itself ran text recognition.
                    InlineLanguageIdentification(text)
                }
            }
        },
        confirmButton = {
            if (error == null && text != null) {
                TextButton(enabled = text.isNotBlank(), onClick = {
                    val corrected = review.text?.trim().orEmpty()
                    if (corrected.isNotEmpty()) {
                        onInsert(corrected)
                        review.dismiss()
                    }
                }) {
                    Text("Add to card")
                }
            }
        },
        dismissButton = { TextButton(onClick = review::dismiss) { Text("Cancel") } },
    )
}
