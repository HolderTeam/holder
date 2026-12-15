package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import team.holder.android.HolderLog
import team.holder.android.ui.openUrlExternally
import androidx.compose.ui.unit.dp
import androidx.compose.ui.Alignment
import androidx.compose.material3.TextButton
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.MaterialTheme
import androidx.compose.foundation.layout.Arrangement

/** Tools for developing Holder and troubleshooting it: Detailed logs and the activity log. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DevelopersSettingsScreen(onBack: () -> Unit, onDiagnosticsClick: () -> Unit) {
    val context = LocalContext.current
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Developers") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(Modifier.fillMaxWidth().padding(innerPadding).verticalScroll(rememberScrollState())) {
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
                trailingContent = { Switch(checked = detailedLogs, onCheckedChange = null) },
                modifier = Modifier.toggleable(
                    value = detailedLogs,
                    role = Role.Switch,
                    onValueChange = { HolderLog.setDetailed(context, it) },
                ),
            )
            ListItem(
                content = { Text("Diagnostics") },
                supportingContent = { Text("Activity log") },
                trailingContent = { Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null) },
                modifier = Modifier.fillMaxWidth().clickable(onClick = onDiagnosticsClick),
            )
            HelpImproveHolder(Modifier.padding(16.dp)) { openUrlExternally(context, NEW_ISSUE_URL) }
        }
    }
}

private const val NEW_ISSUE_URL = "https://github.com/HolderTeam/holder/issues/new"

/** An invitation to testers and contributors, for those who find their way here. */
@Composable
private fun HelpImproveHolder(modifier: Modifier, onOpenIssue: () -> Unit) {
    OutlinedCard(modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Help us improve Holder", style = MaterialTheme.typography.titleMedium)
            Text(
                "Holder is an open-source project, and we'd love your help making it better.",
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(
                "Congratulations, you've found the developer settings! We want you to be part of the project. " +
                    "We're looking for testers, curious users and people with good ideas.",
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(
                "If something went wrong, something could work better, or you have an idea for a new feature, " +
                    "please open an issue on GitHub. That's a valuable contribution to the project.",
                style = MaterialTheme.typography.bodyMedium,
            )
            TextButton(onClick = onOpenIssue, modifier = Modifier.align(Alignment.End)) { Text("Open an issue") }
        }
    }
}
