package team.holder.android.ui.screens

import android.widget.Toast
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.MissingProject
import team.holder.android.contract.MissingProjectReason
import team.holder.android.sync.syncNow
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.rememberLocalNetworkPermission

private const val UNREADABLE = "Holder can't read what Home says about it. It may be from a newer version of Holder."

/** The projects to list. One that is only waiting for its cards has a row in the project list
 * already, which says so. */
fun notInTheList(missing: List<MissingProject>): List<MissingProject> =
    missing.filter { it.reason != MissingProjectReason.NOT_FETCHED }

/** The line under the project list, or null. A project somebody deleted here themselves isn't
 * news: Settings lists those too. */
fun missingProjectsLabel(missing: List<MissingProject>): String? =
    when (val count = notInTheList(missing).count { it.reason != MissingProjectReason.REMOVED_HERE }) {
        0 -> null
        1 -> "1 project isn't on this device"
        else -> "$count projects aren't on this device"
    }

/** Why a project isn't here, and what to do about it. */
fun whyMissing(project: MissingProject): String = when (project.reason) {
    MissingProjectReason.REMOVED_HERE -> when {
        project.canBeOpened -> "It was deleted from this device."
        project.error != null -> "It was deleted from this device. $UNREADABLE"
        else -> "It was deleted from this device. It has never synced and its files here are gone, so there's nothing to bring back."
    }
    MissingProjectReason.NEVER_SYNCED ->
        "It has never synced, so its cards are only on the device it was made on. Set up sync there, and it will come here too."
    MissingProjectReason.NOT_FETCHED -> "Its cards haven't been fetched yet."
    MissingProjectReason.CANNOT_OPEN -> if (project.canBeOpened) "Holder couldn't open it here yet." else UNREADABLE
}

/** The dialog, with reading the list and bringing one back. [onChanged] runs after one came back. */
@Composable
fun MissingProjects(onChanged: suspend () -> Unit, onDismiss: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var missing by remember { mutableStateOf<List<MissingProject>?>(null) }
    var busy by remember { mutableStateOf(false) }
    var problem by remember { mutableStateOf<String?>(null) }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)

    suspend fun refresh() {
        runCatching { withContext(Dispatchers.IO) { HolderNative.listMissingProjects() } }
            .onSuccess { missing = notInTheList(it) }
            .onFailure { problem = "Couldn't look for your projects: ${it.message}" }
    }
    LaunchedEffect(Unit) { refresh() }

    MissingProjectsDialog(
        missing = missing,
        busy = busy,
        problem = problem,
        onBringBack = { project ->
            if (!busy) {
                busy = true
                problem = null
                scope.launch {
                    runCatching { withContext(Dispatchers.IO) { HolderNative.openMissingProject(project.projectId) } }
                        .onSuccess { opened ->
                            // Its row says so if its cards can't be fetched yet.
                            val blocked = syncNow(listOf(opened), localNetwork)
                            blocked?.let { Toast.makeText(context, it, Toast.LENGTH_LONG).show() }
                            onChanged()
                            refresh()
                        }
                        .onFailure { problem = "Couldn't bring it back: ${it.message}" }
                    busy = false
                }
            }
        },
        onDismiss = onDismiss,
    )
}

@Composable
fun MissingProjectsDialog(
    missing: List<MissingProject>?,
    busy: Boolean,
    problem: String?,
    onBringBack: (MissingProject) -> Unit,
    onDismiss: () -> Unit,
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Not on this device") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(16.dp)) {
                problem?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                if (missing?.isEmpty() == true) Text("All your projects are on this device.")
                missing?.forEach { project ->
                    Column {
                        Text(project.name ?: "A project whose name can't be read", style = MaterialTheme.typography.titleMedium)
                        Text(whyMissing(project), style = MaterialTheme.typography.bodyMedium)
                        if (project.canBeOpened) {
                            TextButton(enabled = !busy, onClick = { onBringBack(project) }) {
                                Text(if (project.reason == MissingProjectReason.REMOVED_HERE) "Bring back" else "Try again")
                            }
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } },
    )
}
