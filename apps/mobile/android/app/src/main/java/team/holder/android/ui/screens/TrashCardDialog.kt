package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.text.style.TextAlign
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.onSubscription
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.TrashCardChildren
import team.holder.android.ui.LoadState

@Composable
internal fun TrashCardDialog(
    projectId: String,
    cardId: String,
    cardTitle: String,
    onDismiss: () -> Unit,
    onTrashed: () -> Unit,
    leafTitle: String = "Delete \"$cardTitle\"?",
    leafMessage: String? = null,
    leafCancelLabel: String = "Cancel",
    onLeafCancel: () -> Unit = onDismiss,
    loadChildCount: suspend () -> Int = {
        withContext(Dispatchers.IO) { HolderNative.countCardChildren(projectId, cardId) }
    },
    trash: suspend (TrashCardChildren) -> Unit = { children ->
        withContext(Dispatchers.IO) { HolderNative.deleteCard(projectId, cardId, children) }
    },
) {
    var childCount by remember(projectId, cardId) { mutableStateOf<LoadState<Int>>(LoadState.Loading) }
    var submitting by remember(projectId, cardId) { mutableStateOf(false) }
    var trashError by remember(projectId, cardId) { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val readChildCount by rememberUpdatedState(loadChildCount)

    LaunchedEffect(projectId, cardId) {
        HolderNative.projectDataChanged
            .onSubscription { emit(projectId) }
            .filter { it == projectId }
            .collectLatest {
                childCount = LoadState.Loading
                childCount = try {
                    LoadState.Success(readChildCount())
                } catch (error: CancellationException) {
                    throw error
                } catch (error: Exception) {
                    LoadState.Error(error.message ?: error::class.java.simpleName)
                }
            }
    }

    val count = (childCount as? LoadState.Success)?.value

    fun confirm(children: TrashCardChildren) {
        if (submitting || count == null || (childCount as? LoadState.Success)?.value != count) return
        submitting = true
        trashError = null
        scope.launch(Dispatchers.Main.immediate) {
            try {
                trash(children)
            } catch (error: CancellationException) {
                throw error
            } catch (error: Exception) {
                trashError = "Couldn't move the card to Trash: ${error.message ?: error::class.java.simpleName}"
                return@launch
            } finally {
                submitting = false
            }
            onTrashed()
        }
    }

    val hasChildren = count != null && count > 0
    val message = when (val loaded = childCount) {
        LoadState.Loading -> "Checking what's inside it…"
        is LoadState.Error -> "Couldn't check what's inside it: ${loaded.message}"
        is LoadState.Success -> if (loaded.value > 0) {
            val children = if (loaded.value == 1) "The card or chat inside it" else "The ${loaded.value} cards and chats inside it"
            "$children can move up a level to take its place, or go to Trash with it, " +
                "together with anything inside them.\n\nYou can restore cards from the Trash tool, one at a time."
        } else {
            leafMessage
        }
    }
    val body = listOfNotNull(message, trashError).joinToString("\n\n")
    val dismiss = { if (!submitting) onDismiss() }

    AlertDialog(
        onDismissRequest = dismiss,
        title = {
            Text(when {
                hasChildren -> "Move \"$cardTitle\" to Trash?"
                count == 0 -> leafTitle
                else -> "Move to Trash"
            })
        },
        text = if (body.isNotEmpty()) {
            { Text(body, modifier = Modifier.verticalScroll(rememberScrollState())) }
        } else null,
        confirmButton = {
            if (hasChildren) {
                val keepFocus = remember { FocusRequester() }
                Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
                    Button(
                        modifier = Modifier.fillMaxWidth().focusRequester(keepFocus),
                        enabled = !submitting,
                        onClick = { confirm(TrashCardChildren.PROMOTE) },
                    ) { Text("Move to Trash and Keep Children", textAlign = TextAlign.Center) }
                    TextButton(
                        modifier = Modifier.fillMaxWidth(),
                        enabled = !submitting,
                        colors = ButtonDefaults.textButtonColors(contentColor = MaterialTheme.colorScheme.error),
                        onClick = { confirm(TrashCardChildren.TRASH_SUBTREE) },
                    ) { Text("Move Entire Subtree to Trash", textAlign = TextAlign.Center) }
                    TextButton(enabled = !submitting, onClick = dismiss) { Text("Cancel") }
                }
                LaunchedEffect(keepFocus) { keepFocus.requestFocus() }
            } else if (count == 0) {
                TextButton(enabled = !submitting, onClick = { confirm(TrashCardChildren.PROMOTE) }) {
                    Text("Delete")
                }
            }
        },
        dismissButton = {
            if (!hasChildren) {
                TextButton(
                    enabled = !submitting,
                    onClick = { if (!submitting) (if (count == 0) onLeafCancel else onDismiss)() },
                ) { Text(if (count == 0) leafCancelLabel else "Cancel") }
            }
        },
    )
}
