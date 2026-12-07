package team.holder.android.ui.screens

import android.content.ClipData
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.clearText
import androidx.compose.foundation.text.input.setTextAndPlaceCursorAtEnd
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.ui.Alignment
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.Spacer
import androidx.compose.material3.Switch
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.ClipEntry
import androidx.compose.ui.platform.LocalClipboard
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.GitSyncNowResult
import team.holder.android.GitSyncStatus
import team.holder.android.HolderNative
import team.holder.android.contract.ProjectDevice
import team.holder.android.HolderProject
import team.holder.android.readSmallTextFile
import team.holder.android.ui.shareDeviceKeyRequest
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.DeviceRequestStore
import team.holder.android.ui.DeviceRequestOffer
import team.holder.android.ui.addedCheck
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import kotlinx.coroutines.delay
import androidx.lifecycle.compose.LifecycleResumeEffect
import team.holder.android.HolderSettings
import team.holder.android.git.github.DeviceRequestIssue
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.canAddDevices
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.network.LocalNetworkAccess
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.Output
import team.holder.android.ui.OutputKind
import team.holder.android.ui.OutputLog
import team.holder.android.ui.OutputPane
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.rememberLocalNetworkPermission

private val TIMESTAMP_FORMAT = DateTimeFormatter.ofPattern("MMM d, HH:mm").withZone(ZoneId.systemDefault())

private fun formatEpochSeconds(epochSeconds: Long?): String =
    epochSeconds?.let { TIMESTAMP_FORMAT.format(Instant.ofEpochSecond(it)) } ?: "never"

// A pull that hit a genuine conflict (the same card changed on both this device and the
// remote) still reports "succeeded" -- it was resolved, not failed -- so this is the only way
// the user finds out a "(conflicted copy)" card now exists and is worth a look.
private fun conflictsSuffix(conflictsResolved: Int): String =
    if (conflictsResolved > 0) {
        " ($conflictsResolved conflict ${if (conflictsResolved == 1) "copy" else "copies"} preserved)"
    } else {
        ""
    }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun GitSyncScreen(project: HolderProject, onBack: () -> Unit, onSetUpSync: () -> Unit) {
    val currentRemoteUrl = project.gitRemoteUrl
    var pubkeyLine by remember { mutableStateOf("") }
    var syncStatus by remember(project.projectId) { mutableStateOf<GitSyncStatus?>(null) }
    // Everything the screen's actions report goes to the output pane, so the controls stay put.
    val output = remember(project.projectId) { OutputLog() }
    // The action running, so its own button can say so while the others wait.
    var busyLabel by remember { mutableStateOf<String?>(null) }
    val isBusy = busyLabel != null
    val scope = rememberCoroutineScope()
    val clipboard = LocalClipboard.current
    fun copy(label: String, text: String) {
        scope.launch { clipboard.setClipEntry(ClipEntry(ClipData.newPlainText(label, text))) }
    }
    val context = LocalContext.current
    val showDetails by HolderSettings.showSyncDetails(context).collectAsState(initial = false)
    val backgroundSync by HolderSettings.gitBackgroundSyncEnabled(context)
        .collectAsState(initial = HolderSettings.GIT_BACKGROUND_SYNC_DEFAULT)
    var nowSeconds by remember { mutableLongStateOf(System.currentTimeMillis() / 1000) }
    val githubOwnerRepo = currentRemoteUrl?.let(::parseGitHubOwnerRepo)
    // Shown once registering this device has failed: the owner may be someone else.
    var offerKeyRequest by remember(project.projectId, currentRemoteUrl) { mutableStateOf(false) }
    val otherDeviceRequest = remember(project.projectId, currentRemoteUrl) { TextFieldState() }
    // Signed in to GitHub as an account that can't add devices to the repository: registering
    // this device can only fail, so only the key request is offered. GitHub's answer decides;
    // until it comes, or if it can't be had, the owner's name in the URL does.
    val githubStatus by GitHubConnection.statusFlow.collectAsState()
    val connectedLogin = (githubStatus as? GitHubStatus.Connected)?.login
    // Loaded here too: a notification can open this screen before any other has loaded it.
    LaunchedEffect(Unit) { runCatching { GitHubConnection.status(context) } }
    var repositoryAccess by remember(project.projectId) { mutableStateOf<RepositoryAccess?>(null) }
    LaunchedEffect(connectedLogin, githubOwnerRepo) {
        repositoryAccess = null
        val (owner, repo) = githubOwnerRepo ?: return@LaunchedEffect
        if (connectedLogin == null) return@LaunchedEffect
        repositoryAccess = (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value
    }
    val signedInAsSomeoneElse = githubOwnerRepo != null && connectedLogin != null &&
        !canAddDevices(repositoryAccess, connectedLogin, githubOwnerRepo.first)

    // Other devices' requests, for an account that can add them.
    var otherRequests by remember(project.projectId) { mutableStateOf<List<DeviceRequestIssue>>(emptyList()) }
    var otherRequestsReload by remember(project.projectId) { mutableIntStateOf(0) }
    // Added or declined here: hidden at once, since GitHub's list of open issues can take a
    // moment to drop one just closed.
    // Keyed `owner/repo#number`: issue numbers are per repository.
    var handledRequests by remember(project.projectId) { mutableStateOf(emptySet<String>()) }
    LaunchedEffect(repositoryAccess, otherRequestsReload, githubOwnerRepo) {
        // Never shown against another repository: issue numbers are per repository.
        if (otherRequests.any { it.repository != githubOwnerRepo?.let { (o, r) -> "$o/$r" } }) otherRequests = emptyList()
        val (owner, repo) = githubOwnerRepo ?: return@LaunchedEffect
        if (repositoryAccess != RepositoryAccess.Admin) return@LaunchedEffect
        // A failed reload keeps the rows shown, so a retry stays possible during an outage.
        (GitHubConnection.openDeviceRequests(context, owner, repo) as? GitHubResult.Success)?.value?.let { otherRequests = it }
    }
    // The devices recorded in this project, for an account that can remove them.
    var devices by remember(project.projectId) { mutableStateOf<List<ProjectDevice>>(emptyList()) }
    var devicesReload by remember(project.projectId) { mutableIntStateOf(0) }
    // A device to remove, with its key as GitHub has it, for the owner to confirm.
    var confirmRemove by remember(project.projectId) { mutableStateOf<Pair<ProjectDevice, GitHubConnection.KeyLookup>?>(null) }
    LaunchedEffect(repositoryAccess, devicesReload) {
        if (repositoryAccess != RepositoryAccess.Admin) return@LaunchedEffect
        runCatching { withContext(Dispatchers.IO) { HolderNative.listProjectDevices(project.projectId) } }
            .onSuccess { devices = it }
            .onFailure { output.add("Devices", Output.needsYou("Couldn't read this project's devices.", it.message ?: it::class.java.simpleName)) }
    }
    val chooseRequestFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val text = runCatching { readSmallTextFile(context, uri) }.getOrNull()
        if (text == null) {
            // Never leave an earlier request ready to add in place of the one chosen.
            otherDeviceRequest.clearText()
            output.add("Add device", Output.needsYou("Couldn't read that file."))
        } else {
            otherDeviceRequest.setTextAndPlaceCursorAtEnd(text)
        }
    }

    fun shareKeyRequest() {
        scope.launch {
            runCatching { shareDeviceKeyRequest(context, project.projectId, project.name, githubOwnerRepo) }
                .onFailure { output.add("Device key request", Output.needsYou("Couldn't send the request.", it.message ?: it::class.java.simpleName)) }
        }
    }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)

    suspend fun refreshSyncStatus() {
        nowSeconds = System.currentTimeMillis() / 1000
        runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }
            .onSuccess { syncStatus = it }
    }

    // Read again every half minute and on returning to the page: background sync may have run
    // meanwhile, and "synced 2 minutes ago" has to keep counting.
    LaunchedEffect(project.projectId) {
        while (true) {
            delay(30_000)
            refreshSyncStatus()
        }
    }
    LifecycleResumeEffect(project.projectId) {
        val job = scope.launch { refreshSyncStatus() }
        onPauseOrDispose { job.cancel() }
    }

    LaunchedEffect(project.projectId, currentRemoteUrl) {
        pubkeyLine = runCatching {
            // This project's own key, not a device-wide one -- most git hosts (GitHub
            // included) reject the same public key being registered as a deploy key on more
            // than one repository, so a shared key would only ever actually work for
            // whichever project registered it first.
            withContext(Dispatchers.IO) { GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(project.projectId)) }
        }.getOrElse { "" }
        refreshSyncStatus()
    }

    /** Asks for local network access before running [action] against the saved remote.
     * Its result goes to the output pane under [label], then [after] runs. A sync's failure
     * that the status line now explains is marked as on the page, so the pane doesn't repeat it. */
    fun runAction(
        label: String,
        syncs: Boolean = false,
        after: () -> Unit = {},
        action: suspend () -> Output,
    ) {
        if (isBusy) return
        busyLabel = label
        output.add(label, OutputKind.Progress, "Working…")
        scope.launch {
            val blocked = localNetwork.ensureAllowed(currentRemoteUrl?.let(LocalNetworkAccess::hostOfGitRemote))
            if (blocked != null) {
                output.add(label, Output.needsYou(blocked))
                refreshSyncStatus()
            } else {
                val result = runCatching { withContext(Dispatchers.IO) { action() } }
                    .getOrElse { Output.needsYou("Failed.", it.message ?: it::class.java.simpleName) }
                refreshSyncStatus()
                val explained = syncs && result.kind == OutputKind.NeedsYou && syncStatus?.lastSyncError != null
                output.add(label, if (explained) result.copy(onPage = true) else result)
            }
            busyLabel = null
            after()
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Project Sync") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
        bottomBar = { OutputPane(output, onCopy = { copy("Output", it) }) },
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(innerPadding)
                .consumeWindowInsets(innerPadding)
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
        ) {
            if (currentRemoteUrl.isNullOrBlank()) {
                Text("This project is stored on this device only.")
                TextButton(onClick = onSetUpSync, enabled = !isBusy) { Text("Set up sync") }
            }
            syncStatus?.takeUnless { currentRemoteUrl.isNullOrBlank() }?.let { status ->
                val lastErrorKind = status.lastSyncError?.let(::syncErrorKind)
                val line = syncStatusLine(status, nowSeconds, backgroundSync)
                Text(
                    line.text,
                    style = MaterialTheme.typography.bodyLarge,
                    color = if (line.needsYou) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface,
                )
                if (showDetails) {
                        Text(
                            "Last push: ${formatEpochSeconds(status.lastPushAt)} (${status.lastPushStatus ?: "none"})\n" +
                                "Last pull: ${formatEpochSeconds(status.lastPullAt)} (${status.lastPullStatus ?: "none"})\n" +
                                "Uncommitted changes: ${status.uncommittedChangesCount}, unpushed commits: ${status.unpushedCommitsCount}" +
                                (status.lastSyncError?.let { "\n$it" } ?: ""),
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                    }

                    // A GitHub remote's deploy key is something Holder registers automatically
                    // (ensureProjectRepo/RecoverProjectScreen), never something a regular user is
                    // expected to paste by hand -- so when it's this specific remote failing, the
                    // real fix is re-running that same registration, not surfacing the raw device
                    // key section above (which stays collapsed for a GitHub remote regardless, see
                    // defaultShowDeviceKey). Covers exactly the case a pre-per-project-key-fix
                    // project actually hits: a genuinely new key that was simply never registered.
                    if (githubOwnerRepo != null && lastErrorKind?.offersRegisterDevice == true && !signedInAsSomeoneElse) {
                        val (owner, repo) = githubOwnerRepo
                        Button(
                            enabled = !isBusy,
                            modifier = Modifier.padding(top = 8.dp),
                            onClick = {
                                runAction("Register device") {
                                    when (val result = GitHubConnection.registerDeployKey(context, project.projectId, owner, repo)) {
                                        is GitHubResult.Success -> {
                                            val retry = HolderNative.pullGit(project.projectId)
                                            if (retry.errorMessage == null) {
                                                Output.done("Registered this device with GitHub, and pulled.")
                                            } else {
                                                Output.needsYou("Registered this device with GitHub, but the pull failed.", retry.errorMessage)
                                            }
                                        }
                                        is GitHubResult.Failure -> {
                                            offerKeyRequest = true
                                            Output.needsYou("Couldn't register this device: ${githubErrorMessage(result.error)}")
                                        }
                                    }
                                }
                            },
                        ) { Text(if (busyLabel == "Register device") "Registering…" else "Register device with GitHub") }
                    }
                    // Also while this device's request awaits confirmation: the sync that checks it
                    // can fail for other reasons, such as no connection, and Retry must stay.
                    val requestPending = githubOwnerRepo != null &&
                        DeviceRequestStore.issueNumber(context, project.projectId, "${githubOwnerRepo.first}/${githubOwnerRepo.second}") != null
                    if (signedInAsSomeoneElse && githubOwnerRepo != null && (lastErrorKind?.offersRegisterDevice == true || requestPending)) {
                        DeviceRequestOffer(project.projectId, githubOwnerRepo.first, githubOwnerRepo.second, repositoryAccess, onAdded = {
                            val result = runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncNow(project.projectId) } }.getOrNull()
                            if (result != null) output.add("Sync", syncNowOutput(result))
                            refreshSyncStatus()
                            addedCheck(result != null && result.pullAttempted && result.pullError == null, result?.pullError)
                        })
                    }
                    if (offerKeyRequest || (githubOwnerRepo != null && lastErrorKind?.offersRegisterDevice == true)) {
                        Text(
                            if (signedInAsSomeoneElse) {
                                "This repository belongs to ${githubOwnerRepo?.first}, so only they can add this " +
                                    "device. Send them a device key request to add from their Holder."
                            } else {
                                "If someone else owns this repository, only they can add this device. " +
                                    "Send them a device key request to add from their Holder."
                            },
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(top = 8.dp),
                        )
                        Button(
                            enabled = pubkeyLine.isNotBlank(),
                            onClick = { shareKeyRequest() },
                            modifier = Modifier.padding(top = 4.dp),
                        ) { Text("Send device key request") }
                    }
                }

                if (!currentRemoteUrl.isNullOrBlank()) {
                    Row(modifier = Modifier.padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                        Button(
                            enabled = !isBusy,
                            onClick = {
                                runAction("Sync", syncs = true) {
                                    // A single forced pull-then-push operation, not two independent
                                    // calls -- a failed pull always skips the push phase, so this can
                                    // never push on top of a pull that didn't actually succeed.
                                    syncNowOutput(HolderNative.gitSyncNow(project.projectId))
                                }
                            },
                        ) { Text(if (busyLabel == "Sync") "Syncing…" else "Sync now") }
                        if (showDetails) {
                            TextButton(
                                enabled = !isBusy,
                                onClick = {
                                    runAction("Push", syncs = true) {
                                        val result = HolderNative.pushGit(project.projectId)
                                        result.errorMessage?.let { Output.needsYou(statusText(result.status), it) } ?: Output.done(statusText(result.status))
                                    }
                                },
                                modifier = Modifier.padding(start = 8.dp),
                            ) { Text(if (busyLabel == "Push") "Pushing…" else "Push") }
                            TextButton(
                                enabled = !isBusy,
                                onClick = {
                                    runAction("Pull", syncs = true) {
                                        val result = HolderNative.pullGit(project.projectId)
                                        val text = statusText(result.status, conflictsSuffix(result.conflictsResolved))
                                        result.errorMessage?.let { Output.needsYou(text, it) } ?: Output.done(text)
                                    }
                                },
                            ) { Text(if (busyLabel == "Pull") "Pulling…" else "Pull") }
                        }
                    }
                }

                // GitHub lets only a personal repository's owner add deploy keys, so the owner's
                // Holder adds the keys of other devices: a collaborator's, or the owner's own laptop.
                // Hidden for an account that can't add them. The owner sees requests as cards;
                // pasting one by hand is a detail.
                if (githubOwnerRepo != null && !signedInAsSomeoneElse && (showDetails || repositoryAccess == RepositoryAccess.Admin)) {
                    val (owner, repo) = githubOwnerRepo
                    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                    Text("Other devices", style = MaterialTheme.typography.titleMedium)
                    if (repositoryAccess == RepositoryAccess.Admin) {
                        val repository = "$owner/$repo"
                        var autoApprove by remember(project.projectId, repository) {
                            mutableStateOf(DeviceRequestStore.autoApprove(context, project.projectId, repository))
                        }
                        Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Add collaborators' devices automatically")
                                Text(
                                    "When someone who can push to this repository asks from their Holder, this phone adds " +
                                        "their device without asking you. Otherwise you're notified, and add it here.",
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
                    // Requests collaborators' devices filed on GitHub. Adding one checks with GitHub
                    // that its author can still push here.
                    otherRequests.filter { "${it.repository}#${it.number}" !in handledRequests }.forEach { issue ->
                        val device = issue.request?.deviceName ?: "a device"
                        OutlinedCard(modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                            Text(
                                if (issue.request != null) "${issue.authorLogin} asks to add $device." else
                                    "${issue.authorLogin}'s request #${issue.number} can't be read.",
                                modifier = Modifier.padding(start = 16.dp, end = 16.dp, top = 16.dp),
                            )
                            Row(modifier = Modifier.fillMaxWidth().padding(8.dp), horizontalArrangement = Arrangement.End) {
                                TextButton(enabled = !isBusy, onClick = {
                                    runAction("Decline", after = { otherRequestsReload++ }) {
                                        when (val declined = GitHubConnection.declineDeviceRequest(context, issue)) {
                                            is GitHubResult.Success -> {
                                                withContext(Dispatchers.Main) { handledRequests = handledRequests + "${issue.repository}#${issue.number}" }
                                                Output.done("Declined $device.")
                                            }
                                            is GitHubResult.Failure -> Output.needsYou("Couldn't decline: ${githubErrorMessage(declined.error)}")
                                        }
                                    }
                                }) { Text("Decline") }
                                if (issue.request != null) {
                                    Button(enabled = !isBusy, onClick = {
                                        runAction("Add $device", after = { otherRequestsReload++ }) {
                                            when (val outcome = GitHubConnection.approveDeviceRequest(context, project.projectId, issue)) {
                                                is GitHubConnection.ApproveOutcome.Added -> {
                                                    withContext(Dispatchers.Main) { handledRequests = handledRequests + "${issue.repository}#${issue.number}" }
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
                                    }) { Text(if (busyLabel == "Add $device") "Adding…" else "Add") }
                                }
                            }
                        }
                    }
                    if (showDetails) {
                    Text(
                        "Paste a device key request, or another device's SSH public key, to let it sync " +
                            "with $owner/$repo. Only the repository's owner can add it.",
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 16.dp),
                    )
                    OutlinedTextField(
                        state = otherDeviceRequest,
                        placeholder = { Text("Holder device key request…") },
                        lineLimits = TextFieldLineLimits.MultiLine(maxHeightInLines = 4),
                        modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
                    )
                    // Some file apps can't hand a request file to Holder; the system picker can.
                    TextButton(onClick = { chooseRequestFile.launch(arrayOf("*/*")) }) { Text("Choose file…") }
                    Button(
                        enabled = !isBusy && otherDeviceRequest.text.isNotBlank(),
                        modifier = Modifier.padding(top = 8.dp),
                        onClick = {
                            val parsed = DeviceKeyRequest.parse(otherDeviceRequest.text.toString())
                            val request = (parsed as? DeviceKeyRequest.Parsed.Found)?.request
                            val ownKey = pubkeyLine.trim().split(Regex("""\s+""")).take(2).joinToString(" ")
                            when {
                                parsed is DeviceKeyRequest.Parsed.Ambiguous ->
                                    output.add("Add device", Output.needsYou("That text holds more than one device key request. Paste just one."))
                                parsed is DeviceKeyRequest.Parsed.Incomplete ->
                                    output.add("Add device", Output.needsYou("One of the keys in that text is incomplete. Paste just one complete request."))
                                request == null -> output.add("Add device", Output.needsYou("No complete SSH public key found in that text."))
                                request.repository != null && !request.repository.equals("$owner/$repo", ignoreCase = true) ->
                                    output.add("Add device", Output.needsYou("That request is for ${request.repository}, not $owner/$repo."))
                                request.publicKeyLine == ownKey ->
                                    output.add("Add device", Output.needsYou("That's this device's own key. Use Register device with GitHub instead."))
                                else -> runAction("Add device") {
                                    when (val result = GitHubConnection.addOtherDeviceKey(context, project.projectId, owner, repo, request)) {
                                        is GitHubResult.Success -> {
                                            otherDeviceRequest.clearText()
                                            Output.done("Added ${request.deviceName ?: "the device"} to $owner/$repo. It can sync now." + result.value.note)
                                        }
                                        is GitHubResult.Failure -> Output.needsYou("Couldn't add the device: ${githubErrorMessage(result.error)}")
                                    }
                                }
                            }
                        },
                    ) { Text("Add device") }
                }

                if (repositoryAccess == RepositoryAccess.Admin && devices.isNotEmpty()) {
                    val repository = "$owner/$repo"
                    Text("Devices given access", style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 16.dp))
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
                            TextButton(enabled = !isBusy, onClick = {
                                runAction("Remove") {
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
                                        else -> "Its key is no longer on ${target.repository}, " +
                                            "so only this project's record of it is left."
                                    },
                                )
                            },
                            confirmButton = {
                                TextButton(onClick = {
                                    confirmRemove = null
                                    runAction("Remove $name", after = { devicesReload++ }) {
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
            }

        }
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

/** A sync's outcome for the output pane: anything that failed needs the person. */
internal fun syncNowOutput(result: GitSyncNowResult): Output {
    val text = syncNowOutcome(
        pullAttempted = result.pullAttempted,
        pullError = result.pullError,
        pushAttempted = result.pushAttempted,
        pushError = result.pushError,
        conflictsSuffix = conflictsSuffix(result.pullConflictsResolved),
    )
    val error = listOfNotNull(result.pullError, result.pushError).joinToString("\n").ifEmpty { null }
    return if (error == null) Output.done(text) else Output.needsYou(text, error)
}

/** A result's status as a line: "nothing_to_push" reads "Nothing to push." */
internal fun statusText(status: String, suffix: String = ""): String =
    status.replace('_', ' ').replaceFirstChar(Char::uppercaseChar) + suffix + "."
