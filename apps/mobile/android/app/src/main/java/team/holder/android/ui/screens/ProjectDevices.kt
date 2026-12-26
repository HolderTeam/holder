package team.holder.android.ui.screens




import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.contract.ProjectDevice
import team.holder.android.git.github.GitHubConnection
import team.holder.android.ui.Output
import team.holder.android.ui.OutputKind
import team.holder.android.ui.OutputLog
import team.holder.android.ui.githubErrorMessage

/** Runs one action at a time for a section of the Contributors page: [busyLabel] names the one
 * running, so its own button can say so while the others wait. Its result goes to [output]. */
private class SectionActions(private val output: OutputLog, private val launch: (suspend () -> Unit) -> Unit) {
    var busyLabel by mutableStateOf<String?>(null)
    val isBusy get() = busyLabel != null

    fun run(label: String, after: () -> Unit = {}, action: suspend () -> Output) {
        if (isBusy) return
        busyLabel = label
        output.add(label, OutputKind.Progress, "Working…")
        launch {
            val result = try {
                withContext(Dispatchers.IO) { action() }
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                Output.needsYou("Failed.", error.message ?: error::class.java.simpleName)
            }
            output.add(label, result)
            busyLabel = null
            after()
        }
    }
}

@Composable
private fun rememberSectionActions(output: OutputLog): SectionActions {
    val scope = rememberCoroutineScope()
    return remember(output) { SectionActions(output) { block -> scope.launch { block() } } }
}

/** Devices an earlier Holder gave access by adding their own key to the repository, for its owner
 * to remove. People signed in to GitHub need none, so nothing shows without one. */
@Composable
internal fun DevicesGivenAccessSection(
    project: HolderProject,
    owner: String,
    repo: String,
    output: OutputLog,
    refresh: Int,
    modifier: Modifier = Modifier,
) {
    val context = LocalContext.current
    val actions = rememberSectionActions(output)
    val repository = "$owner/$repo"
    var devices by remember(project.projectId) { mutableStateOf<List<ProjectDevice>>(emptyList()) }
    var reload by remember(project.projectId) { mutableIntStateOf(0) }
    // A device to remove, with its key as GitHub has it, for the owner to confirm.
    var confirmRemove by remember(project.projectId) { mutableStateOf<Pair<ProjectDevice, GitHubConnection.KeyLookup>?>(null) }
    LaunchedEffect(reload, refresh) {
        runCatching { withContext(Dispatchers.IO) { HolderNative.listProjectDevices(project.projectId) } }
            .onSuccess { devices = it }
            .onFailure { output.add("Devices", Output.needsYou("Couldn't read this project's devices.", it.message ?: it::class.java.simpleName)) }
    }

    Column(modifier = modifier) {
        if (devices.isNotEmpty()) {
            Text("Devices given access", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 16.dp))
            Text(
                "Added by an earlier Holder, each with its own key. A device is removed by itself once its owner can't push to $repository.",
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 4.dp),
            )
            devices.forEach { device ->
                Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(device.deviceName ?: "A device")
                        Text(deviceDetails(device, repository), style = MaterialTheme.typography.bodySmall)
                    }
                    TextButton(enabled = !actions.isBusy, onClick = {
                        actions.run("Remove") {
                            when (val lookup = GitHubConnection.lookUpDeviceKey(context, repository, device)) {
                                is GitHubConnection.KeyLookup.Failed ->
                                    Output.needsYou("Couldn't check the device's key on GitHub: ${githubErrorMessage(lookup.error)}")
                                else -> {
                                    withContext(Dispatchers.Main) { confirmRemove = device to lookup }
                                    Output.done("Checked the device's key on GitHub.")
                                }
                            }
                        }
                    }) { Text("Remove") }
                }
            }
        }
    }

    confirmRemove?.let { (device, lookup) ->
        val name = device.deviceName ?: "this device"
        // Checked when looked up, and what's shown is what's deleted.
        val target = when (lookup) {
            is GitHubConnection.KeyLookup.Found -> lookup.target
            is GitHubConnection.KeyLookup.Gone -> lookup.target
            is GitHubConnection.KeyLookup.Failed -> return@let
        }
        AlertDialog(
            onDismissRequest = { confirmRemove = null },
            title = { Text(if (lookup is GitHubConnection.KeyLookup.Found) "Remove this key?" else "Remove $name's record?") },
            text = {
                // What GitHub has, not what the record says: the record could have been changed.
                Text(
                    when (lookup) {
                        is GitHubConnection.KeyLookup.Found ->
                            "The device with this key won't be able to sync with ${target.repository} any more.\n\n" +
                                "${lookup.key.title}\n${lookup.fingerprint}"
                        else -> "Its key is no longer on ${target.repository}, so only this project's record of it is left."
                    },
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    confirmRemove = null
                    actions.run("Remove $name", after = { reload++ }) {
                        when (val outcome = GitHubConnection.removeDevice(context, project.projectId, target)) {
                            GitHubConnection.RemoveOutcome.Removed -> Output.done("Removed $name.")
                            GitHubConnection.RemoveOutcome.KeyNotFound -> Output.needsYou(
                                "GitHub wouldn't remove $name's key from ${target.repository}, so it was left as it is.",
                            )
                            is GitHubConnection.RemoveOutcome.KeyRemovedNotRecorded -> Output.needsYou(
                                "Removed $name from GitHub, but not from this project. Tap Remove again to retry.",
                                outcome.message,
                            )
                            is GitHubConnection.RemoveOutcome.Failed ->
                                Output.needsYou("Couldn't remove $name: ${githubErrorMessage(outcome.error)}")
                        }
                    }
                }) { Text("Remove") }
            },
            dismissButton = { TextButton(onClick = { confirmRemove = null }) { Text("Cancel") } },
        )
    }
}

/** Who a recorded device is for, when it was added, and its repository when that isn't the
 * project's now. */
internal fun deviceDetails(device: ProjectDevice, current: String): String {
    val added = DateTimeFormatter.ofPattern("d MMM yyyy").withZone(ZoneId.systemDefault())
        .format(Instant.ofEpochSecond(device.addedAt))
    val who = device.hostLogin?.let { "For $it, added " } ?: "Added by hand on "
    val repository = GitHubConnection.deviceRepository(device, current) ?: "a repository whose name can't be read"
    val elsewhere = if (repository.equals(current, ignoreCase = true)) "" else ", on $repository"
    return "$who$added$elsewhere"
}
