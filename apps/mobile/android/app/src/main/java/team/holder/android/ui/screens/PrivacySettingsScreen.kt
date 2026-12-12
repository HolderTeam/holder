package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.RadioButton
import androidx.compose.material3.TextButton
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import kotlinx.coroutines.launch
import team.holder.android.HolderSettings

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PrivacySettingsScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val strict by HolderSettings.strictPrivacyMode(context).collectAsState(initial = null)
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
            AttachmentPrivacyOptions(strict) { enabled ->
                scope.launch { HolderSettings.setStrictPrivacyMode(context, enabled) }
            }
        }
    }
}

@Composable
private fun AttachmentPrivacyOptions(strict: Boolean?, select: (Boolean) -> Unit) {
    Column(Modifier.selectableGroup()) {
        PrivacyOption(
            "Recommended",
            "Automatically make photos and documents searchable. Text recognition runs on your device. " +
                "Google’s ML Kit may send device, usage and diagnostic information to Google. " +
                "It doesn’t send your photos, documents or recognised text.",
            strict == false,
        ) { select(false) }
        PrivacyOption(
            "Strict Privacy",
            "Turn off features that may send diagnostics to third parties. Saved text and text built into PDFs " +
                "remain searchable where supported.",
            strict == true,
        ) { select(true) }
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
internal fun AttachmentPrivacyPrompt() {
    val context = LocalContext.current
    val pending by HolderSettings.attachmentChoicePending(context).collectAsState(initial = false)
    if (!pending) return
    val scope = rememberCoroutineScope()
    var strict by rememberSaveable { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = {},
        title = { Text("Search inside attachments") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                AttachmentPrivacyOptions(strict) { strict = it }
                Text("Searchable text is saved with your project and syncs with it. Change this in Settings → Privacy.")
            }
        },
        confirmButton = {
            TextButton(onClick = { scope.launch { HolderSettings.setStrictPrivacyMode(context, strict) } }) {
                Text("Continue")
            }
        },
    )
}
