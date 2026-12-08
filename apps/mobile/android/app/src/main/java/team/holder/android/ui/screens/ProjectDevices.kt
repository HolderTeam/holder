package team.holder.android.ui.screens

import team.holder.android.displayNameOf

import team.holder.android.deviceKeyRequestFrom

import team.holder.android.OpenedFile

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.clearText
import androidx.compose.foundation.text.input.setTextAndPlaceCursorAtEnd
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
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
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.DeviceRequestIssue
import team.holder.android.git.github.DeviceRequestStore
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubResult
import team.holder.android.readSmallTextFile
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

/** Other devices' requests to sync this project, for the repository's owner to add or decline,
 * and whether to add them without asking. GitHub lets only a personal repository's owner add
 * deploy keys, so the owner's Holder adds the keys of other devices: a collaborator's, or the
 * owner's own laptop. */
@Composable
internal fun DeviceRequestsSection(project: HolderProject, owner: String, repo: String, output: OutputLog, refresh: Int, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val actions = rememberSectionActions(output)
    val repository = "$owner/$repo"
    // Null until GitHub has answered once; a later failure keeps the requests shown, so they can
    // still be added during an outage, and says so above them.
    var requests by remember(project.projectId, repository) { mutableStateOf<List<DeviceRequestIssue>?>(null) }
    var requestsError by remember(project.projectId, repository) { mutableStateOf<GitHubError?>(null) }
    var reload by remember(project.projectId) { mutableIntStateOf(0) }
    // Added or declined here: hidden at once, since GitHub's list of open issues can take a
    // moment to drop one just closed. Keyed `owner/repo#number`: issue numbers are per repository.
    var handled by remember(project.projectId) { mutableStateOf(emptySet<String>()) }
    LaunchedEffect(reload, refresh, repository) {
        val found = try {
            GitHubConnection.openDeviceRequests(context, owner, repo)
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
        }
        when (found) {
            is GitHubResult.Success -> {
                requests = found.value
                requestsError = null
            }
            is GitHubResult.Failure -> requestsError = found.error
        }
    }
    var autoApprove by remember(project.projectId, repository) {
        mutableStateOf(DeviceRequestStore.autoApprove(context, project.projectId, repository))
    }
    val shown = requests?.filter { "${it.repository}#${it.number}" !in handled }

    Column(modifier = modifier) {
        Text("Device requests", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 16.dp))
        deviceRequestsNote(shown, requestsError, ::githubErrorMessage)?.let { note ->
            Text(
                note,
                style = MaterialTheme.typography.bodySmall,
                color = if (requestsError != null) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 4.dp),
            )
        }
        if (requestsError != null) {
            TextButton(onClick = { reload++ }) { Text("Try again") }
        }
        // Adding one checks with GitHub that its author can still push here.
        shown.orEmpty().forEach { issue ->
            val device = issue.request?.deviceName ?: "a device"
            val key = "${issue.repository}#${issue.number}"
            OutlinedCard(modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                Text(
                    if (issue.request != null) "${issue.authorLogin} asks to add $device." else
                        "${issue.authorLogin}'s request #${issue.number} can't be read.",
                    modifier = Modifier.padding(start = 16.dp, end = 16.dp, top = 16.dp),
                )
                Row(modifier = Modifier.fillMaxWidth().padding(8.dp), horizontalArrangement = Arrangement.End) {
                    TextButton(enabled = !actions.isBusy, onClick = {
                        actions.run("Decline", after = { reload++ }) {
                            when (val declined = GitHubConnection.declineDeviceRequest(context, issue)) {
                                is GitHubResult.Success -> {
                                    withContext(Dispatchers.Main) { handled = handled + key }
                                    Output.done("Declined $device.")
                                }
                                is GitHubResult.Failure -> Output.needsYou("Couldn't decline: ${githubErrorMessage(declined.error)}")
                            }
                        }
                    }) { Text("Decline") }
                    if (issue.request != null) {
                        Button(enabled = !actions.isBusy, onClick = {
                            actions.run("Add $device", after = { reload++ }) {
                                when (val outcome = GitHubConnection.approveDeviceRequest(context, project.projectId, issue)) {
                                    is GitHubConnection.ApproveOutcome.Added -> {
                                        withContext(Dispatchers.Main) { handled = handled + key }
                                        Output.done("Added $device for ${outcome.login}. It can sync now." + outcome.record.note)
                                    }
                                    is GitHubConnection.ApproveOutcome.NotAllowed ->
                                        Output.needsYou("${outcome.login} can't push to ${issue.repository}, so $device wasn't added.")
                                    GitHubConnection.ApproveOutcome.Unreadable -> Output.needsYou("That request isn't for ${issue.repository}.")
                                    is GitHubConnection.ApproveOutcome.AddedNotRecorded -> Output.needsYou(
                                        "Added $device for ${outcome.login}, but couldn't record it in this project, " +
                                            "so Holder can't remove it later. Tap Add again to retry.",
                                        outcome.message,
                                    )
                                    GitHubConnection.ApproveOutcome.Edited ->
                                        Output.needsYou("That request was edited after it was filed, so $device wasn't added.")
                                    GitHubConnection.ApproveOutcome.Changed ->
                                        Output.needsYou("That request was closed or changed on GitHub since it was shown, so $device wasn't added.")
                                    is GitHubConnection.ApproveOutcome.AddedNotClosed -> Output.needsYou(
                                        "Added $device for ${outcome.login}, but couldn't close the request on GitHub " +
                                            "(${githubErrorMessage(outcome.error)}). Tap Add again to retry." + outcome.record.note,
                                    )
                                    is GitHubConnection.ApproveOutcome.Failed ->
                                        Output.needsYou("Couldn't add $device: ${githubErrorMessage(outcome.error)}")
                                }
                            }
                        }) { Text(if (actions.busyLabel == "Add $device") "Adding…" else "Add") }
                    }
                }
            }
        }
        Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(modifier = Modifier.weight(1f)) {
                Text("Add contributors' devices automatically")
                Text(
                    "When a contributor asks from their Holder, this phone adds their device without asking you. " +
                        "Otherwise you're notified, and add it here.",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Spacer(modifier = Modifier.width(16.dp))
            Switch(checked = autoApprove, onCheckedChange = {
                autoApprove = it
                DeviceRequestStore.setAutoApprove(context, project.projectId, repository, it)
            })
        }
    }
}

/** The devices recorded in this project, for the repository's owner to remove; with sync
 * details on, adding one by hand from a pasted request or key. */
@Composable
internal fun DevicesGivenAccessSection(
    project: HolderProject,
    owner: String,
    repo: String,
    output: OutputLog,
    showDetails: Boolean,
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
                "Added from Holder. A device is removed by itself once its owner can't push to $repository.",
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
        if (showDetails) AddDeviceByHand(project, owner, repo, output, actions, onAdded = { reload++ })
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

/** Adds another device from a pasted or chosen device key request, or a bare SSH public key. */
@Composable
private fun AddDeviceByHand(project: HolderProject, owner: String, repo: String, output: OutputLog, actions: SectionActions, onAdded: () -> Unit) {
    val context = LocalContext.current
    val request = remember(project.projectId, owner, repo) { TextFieldState() }
    // This project's own key, to refuse adding this device as another.
    var ownKeyLine by remember(project.projectId) { mutableStateOf("") }
    LaunchedEffect(project.projectId) {
        ownKeyLine = runCatching {
            withContext(Dispatchers.IO) { GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(project.projectId)) }
        }.getOrElse { "" }
    }
    val scope = rememberCoroutineScope()
    // The text of a chosen .holder file, while it's what the field holds: it must then be a
    // device request core accepts, however its contents look.
    var chosenMessage by remember(project.projectId) { mutableStateOf<String?>(null) }
    val chooseFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val text = runCatching { readSmallTextFile(context, uri) }.getOrNull()
        chosenMessage = text?.takeIf { displayNameOf(context, uri)?.endsWith(".holder", ignoreCase = true) == true }
        if (text == null) {
            // Never leave an earlier request ready to add in place of the one chosen.
            request.clearText()
            output.add("Add device", Output.needsYou("Couldn't read that file."))
        } else {
            request.setTextAndPlaceCursorAtEnd(text)
        }
    }

    Text("Add a device by hand", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 16.dp))
    Text(
        "Paste a device key request, or another device's SSH public key, to let it sync with $owner/$repo.",
        style = MaterialTheme.typography.bodySmall,
        modifier = Modifier.padding(top = 4.dp),
    )
    OutlinedTextField(
        state = request,
        placeholder = { Text("Holder device key request…") },
        lineLimits = TextFieldLineLimits.MultiLine(maxHeightInLines = 4),
        modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
    )
    // Some file apps can't hand a request file to Holder; the system picker can.
    TextButton(onClick = { chooseFile.launch(arrayOf("*/*")) }) { Text("Choose file…") }
    Button(
        enabled = !actions.isBusy && request.text.isNotBlank(),
        modifier = Modifier.padding(top = 8.dp),
        onClick = { scope.launch {
            val text = request.text.toString()
            // A Holder Message is read by core, so its repository is checked below, or refused: never
            // mined for a key. Only text that isn't one (a bare key, or a request's plain text) goes
            // to the text parser; a bare key names no repository, which is the deliberate way to add
            // a device whose request names a repository since renamed.
            val opened = OpenedFile.of(text).let { sorted ->
                if (text == chosenMessage && sorted == OpenedFile.NotAMessage) {
                    OpenedFile.Refused("This Holder file is damaged. Ask for a new one.")
                } else {
                    sorted
                }
            }
            val parsed = when (opened) {
                is OpenedFile.DeviceRequest ->
                    runCatching { withContext(Dispatchers.IO) { deviceKeyRequestFrom(text) } }.fold(
                        onSuccess = { DeviceKeyRequest.Parsed.Found(it) },
                        onFailure = { failure ->
                            output.add("Add device", Output.needsYou(failure.message ?: "Couldn't read that device request."))
                            return@launch
                        },
                    )
                is OpenedFile.RecoveryKey -> {
                    output.add("Add device", Output.needsYou("That's a recovery key, not a device request."))
                    return@launch
                }
                is OpenedFile.Refused -> {
                    output.add("Add device", Output.needsYou(opened.reason))
                    return@launch
                }
                OpenedFile.NotAMessage -> DeviceKeyRequest.parse(text)
            }
            val found = (parsed as? DeviceKeyRequest.Parsed.Found)?.request
            val ownKey = ownKeyLine.trim().split(Regex("""\s+""")).take(2).joinToString(" ")
            when {
                parsed is DeviceKeyRequest.Parsed.Ambiguous ->
                    output.add("Add device", Output.needsYou("That text holds more than one device key request. Paste just one."))
                parsed is DeviceKeyRequest.Parsed.Incomplete ->
                    output.add("Add device", Output.needsYou("One of the keys in that text is incomplete. Paste just one complete request."))
                found == null -> output.add("Add device", Output.needsYou("No complete SSH public key found in that text."))
                found.repository != null && !found.repository.equals("$owner/$repo", ignoreCase = true) ->
                    output.add("Add device", Output.needsYou("That request is for ${found.repository}, not $owner/$repo."))
                found.publicKeyLine == ownKey ->
                    output.add("Add device", Output.needsYou("That's this device's own key. Use Register device with GitHub on the Sync page instead."))
                else -> actions.run("Add device", after = onAdded) {
                    when (val result = GitHubConnection.addOtherDeviceKey(context, project.projectId, owner, repo, found)) {
                        is GitHubResult.Success -> {
                            withContext(Dispatchers.Main) { request.clearText() }
                            Output.done("Added ${found.deviceName ?: "the device"} to $owner/$repo. It can sync now." + result.value.note)
                        }
                        is GitHubResult.Failure -> Output.needsYou("Couldn't add the device: ${githubErrorMessage(result.error)}")
                    }
                }
            }
        } },
    ) { Text(if (actions.busyLabel == "Add device") "Adding…" else "Add device") }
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

/** What the device requests section says above its cards: that GitHub couldn't be asked, that
 * it's still asking, or that no one is waiting; null when the cards say it all. [shown] is null
 * until GitHub has answered once. */
internal fun deviceRequestsNote(shown: List<DeviceRequestIssue>?, error: GitHubError?, describe: (GitHubError) -> String): String? = when {
    error != null -> "Couldn't get device requests from GitHub: ${describe(error)}"
    shown == null -> "Checking…"
    shown.isEmpty() -> "None waiting."
    else -> null
}

/** The Sync page's line when other devices are waiting to be added; null when none are. */
internal fun deviceRequestsLine(requests: List<DeviceRequestIssue>): String? = when {
    requests.isEmpty() -> null
    requests.size == 1 -> "${requests[0].authorLogin} asks to add ${requests[0].request?.deviceName ?: "a device"}"
    else -> "${requests.size} devices ask to be added"
}
