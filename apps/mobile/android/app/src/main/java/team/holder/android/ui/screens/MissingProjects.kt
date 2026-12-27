package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import team.holder.android.contract.MissingProject
import team.holder.android.contract.MissingProjectReason

private const val UNREADABLE = "Holder can't read what Home says about it. It may be from a newer version of Holder."

/** The projects to tell about here. One that is only waiting for its cards has a row in the
 * project list already, which says so. */
fun notInTheList(missing: List<MissingProject>): List<MissingProject> =
    missing.filter { it.reason != MissingProjectReason.NOT_FETCHED }

fun missingProjectsLabel(count: Int): String =
    if (count == 1) "1 project isn't on this device" else "$count projects aren't on this device"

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

@Composable
fun MissingProjectsDialog(
    missing: List<MissingProject>,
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
                missing.forEach { project ->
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
