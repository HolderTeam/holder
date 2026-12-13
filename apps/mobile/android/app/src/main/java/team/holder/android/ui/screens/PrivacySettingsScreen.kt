package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import team.holder.android.OnDeviceMlKit

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PrivacySettingsScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    // Null until the stored value loads, so an unset choice isn't confused with loading.
    val stored by remember(context) { OnDeviceMlKit.allowed(context).map { StoredChoice(it) } }
        .collectAsState(initial = null)
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Privacy") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(Modifier.padding(innerPadding).verticalScroll(rememberScrollState())) {
            when (val choice = stored) {
                null -> Unit
                // Not chosen yet: ask here, as the prompt would. Saving clears any waiting prompt.
                StoredChoice(null) -> UnsetMlKitChoice { allowed ->
                    scope.launch { OnDeviceMlKit.setAllowed(context, allowed) }
                }
                else -> MlKitPrivacyOptions(choice.allowed) { allowed ->
                    scope.launch { OnDeviceMlKit.setAllowed(context, allowed) }
                }
            }
        }
    }
}

private const val CHOICE_NOTE = "This choice applies to every on-device feature. Searchable text from " +
    "attachments is saved with your project and syncs with it."

private data class StoredChoice(val allowed: Boolean?)

/** The one-time choice, as the prompt asks it, with Recommended selected until the user picks. */
@Composable
private fun UnsetMlKitChoice(save: (Boolean) -> Unit) {
    var allowed by rememberSaveable { mutableStateOf(true) }
    MlKitPrivacyOptions(allowed) { allowed = it }
    Text(CHOICE_NOTE, Modifier.padding(horizontal = 16.dp))
    Button(onClick = { save(allowed) }, modifier = Modifier.padding(16.dp)) { Text("Save") }
}

@Composable
private fun MlKitPrivacyOptions(allowed: Boolean?, select: (Boolean) -> Unit) {
    Column(Modifier.selectableGroup()) {
        PrivacyOption(
            "Recommended",
            "Use on-device features such as searchable photos and documents and language identification. " +
                "They run on your device with Google’s ML Kit, which may send device, usage and diagnostic " +
                "information to Google, such as which language was identified. " +
                "It doesn’t send your photos, documents or text.",
            allowed == true,
        ) { select(true) }
        PrivacyOption(
            "Strict Privacy",
            "Turn off features that may send diagnostics to third parties. Saved text and text built into PDFs " +
                "remain searchable where supported.",
            allowed == false,
        ) { select(false) }
    }
}

@Composable
private fun PrivacyOption(title: String, description: String, selected: Boolean, onClick: () -> Unit) {
    ListItem(
        modifier = Modifier.selectable(selected, role = Role.RadioButton, onClick = onClick),
        leadingContent = { RadioButton(selected, onClick = null) },
        content = { Text(title) },
        supportingContent = { Text(description) },
    )
}

@Composable
internal fun OnDeviceMlKitPrompt() {
    val context = LocalContext.current
    val pending by OnDeviceMlKit.choicePending(context).collectAsState(initial = false)
    if (!pending) return
    val scope = rememberCoroutineScope()
    // Asked once, for every ML Kit feature. The dialog can only be closed by choosing.
    var allowed by rememberSaveable { mutableStateOf(true) }
    AlertDialog(
        onDismissRequest = {},
        title = { Text("On-device features") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                MlKitPrivacyOptions(allowed) { allowed = it }
                Text("$CHOICE_NOTE Change this in Settings → Privacy.")
            }
        },
        confirmButton = {
            TextButton(onClick = { scope.launch { OnDeviceMlKit.setAllowed(context, allowed) } }) {
                Text("Continue")
            }
        },
    )
}
