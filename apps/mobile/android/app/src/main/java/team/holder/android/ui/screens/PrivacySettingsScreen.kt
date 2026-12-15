package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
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
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ProvideTextStyle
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
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import team.holder.android.OnDeviceMlKit
import team.holder.android.HolderLog
import androidx.compose.foundation.selection.toggleable
import androidx.compose.material3.Switch
import androidx.compose.material3.HorizontalDivider
import team.holder.android.ui.openUrlExternally

private const val PRIVACY_POLICY_URL = "https://www.holder.team/privacy/"
private const val FEATURES_TITLE = "Text and language features"

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PrivacySettingsScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    // Null until the stored value loads, so an unset choice isn't confused with loading.
    val stored by remember(context) { OnDeviceMlKit.allowed(context).map { StoredChoice(it) } }
        .collectAsState(initial = null)
    // Before the user has chosen, the screen asks as the prompt does, with Recommended selected.
    var draft by rememberSaveable { mutableStateOf(true) }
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
        val choice = stored ?: return@Scaffold
        Column(Modifier.padding(innerPadding).verticalScroll(rememberScrollState())) {
            Text(
                FEATURES_TITLE,
                style = MaterialTheme.typography.titleMedium,
                modifier = Modifier.padding(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 12.dp),
            )
            val unset = choice.allowed == null
            MlKitChoice(
                selected = if (unset) draft else choice.allowed,
                modifier = Modifier.padding(horizontal = 16.dp),
            ) { allowed ->
                if (unset) draft = allowed else scope.launch { OnDeviceMlKit.setAllowed(context, allowed) }
            }
            Row(
                Modifier.fillMaxWidth().padding(8.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.End),
            ) {
                TextButton(onClick = { openUrlExternally(context, PRIVACY_POLICY_URL) }) { Text("Privacy policy") }
                // Saving the first choice here also clears any waiting prompt.
                if (unset) {
                    Button(onClick = { scope.launch { OnDeviceMlKit.setAllowed(context, draft) } }) { Text("Save") }
                }
            }
            HorizontalDivider()
            val detailedLogs by remember(context) { HolderLog.observeDetailed(context) }
                .collectAsState(initial = HolderLog.detailed(context))
            ListItem(
                content = { Text("Detailed logs") },
                supportingContent = {
                    Text(
                        "Record error details on this phone for developing and troubleshooting. They can include " +
                            "account and file names. Nothing is sent to Google, Holder or anywhere else.",
                    )
                },
                trailingContent = {
                    Switch(checked = detailedLogs, onCheckedChange = null)
                },
                modifier = Modifier.toggleable(
                    value = detailedLogs,
                    role = Role.Switch,
                    onValueChange = { HolderLog.setDetailed(context, it) },
                ),
            )
        }
    }
}

private data class StoredChoice(val allowed: Boolean?)

/**
 * The explanation and the two options, shared by the prompt and the Privacy screen. [modifier]
 * pads the paragraphs; the options keep their list-item padding.
 */
@Composable
private fun MlKitChoice(selected: Boolean?, modifier: Modifier, select: (Boolean) -> Unit) {
    // Match the option descriptions, in the dialog and on the screen.
    ProvideTextStyle(MaterialTheme.typography.bodyMedium) {
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(
                "Holder on Android uses Google’s on-device machine learning technology (ML Kit) for text " +
                    "recognition, language identification and translation.",
                modifier,
            )
            Text("Your images and text stay on your device; they aren’t uploaded to Google.", modifier)
            Text(
                "Google collects technical and usage information (“telemetry”), which it says helps improve its " +
                    "technology, diagnose problems and prevent misuse.",
                modifier,
            )
            // A promise about the desktop app and daemon: they send no telemetry. Any future crash
            // reporting or usage data there must be explicit opt-in, and this text must say so.
            Text(
                "Holder desktop extracts text locally using open-source tools, without telemetry, and syncs to " +
                    "your phone.",
                modifier,
            )
            Column(Modifier.selectableGroup()) {
                PrivacyOption(
                    "Recommended",
                    "Make text in photos and scanned PDFs searchable, identify and translate languages.",
                    selected == true,
                ) { select(true) }
                PrivacyOption(
                    "Strict Privacy",
                    "Disable ML Kit. New photos and scans won’t be read.",
                    selected == false,
                ) { select(false) }
            }
        }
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
        // One size below the dialog default, so the title fits one line at normal font sizes.
        title = { Text(FEATURES_TITLE, style = MaterialTheme.typography.titleLarge) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                MlKitChoice(allowed, Modifier) { allowed = it }
                Text(
                    "You can change your preference at any time in Settings → Privacy.",
                    Modifier.padding(top = 12.dp),
                )
            }
        },
        dismissButton = {
            TextButton(onClick = { openUrlExternally(context, PRIVACY_POLICY_URL) }) { Text("Privacy policy") }
        },
        confirmButton = {
            TextButton(onClick = { scope.launch { OnDeviceMlKit.setAllowed(context, allowed) } }) {
                Text("Continue")
            }
        },
    )
}
