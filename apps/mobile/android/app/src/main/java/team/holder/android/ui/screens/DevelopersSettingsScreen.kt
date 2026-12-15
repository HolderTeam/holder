package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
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
            HelpImproveHolder(
                Modifier.padding(16.dp),
                onBrowseIssues = { openUrlExternally(context, ISSUES_URL) },
                onOpenIssue = { openUrlExternally(context, NEW_ISSUE_URL) },
            )
        }
    }
}

private const val ISSUES_URL = "https://github.com/HolderTeam/holder/issues"
private const val NEW_ISSUE_URL = "$ISSUES_URL/new"

/** An invitation to testers and contributors, for those who find their way here. */
@Composable
private fun HelpImproveHolder(modifier: Modifier, onBrowseIssues: () -> Unit, onOpenIssue: () -> Unit) {
    OutlinedCard(modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Help us improve Holder", style = MaterialTheme.typography.titleMedium)
            Text(
                "Congratulations, you've found the developer settings! Consider yourself part of the Holder Team.",
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(
                "Holder is open source. We plan its development in GitHub issues, and we need you to take part!",
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(
                "Report bugs and sharp edges, tell us what felt too complicated or didn't work the way you wanted, " +
                    "suggest improvements, or join the discussion on existing issues.",
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(
                "Your experience helps make Holder better for everyone. Together, we're taking back control of our " +
                    "own knowledge, our own data and our own technology.",
                style = MaterialTheme.typography.bodyMedium,
            )
            Row(Modifier.align(Alignment.End), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                TextButton(onClick = onBrowseIssues) { Text("Browse issues") }
                TextButton(onClick = onOpenIssue) { Text("Open an issue") }
            }
        }
    }
}
