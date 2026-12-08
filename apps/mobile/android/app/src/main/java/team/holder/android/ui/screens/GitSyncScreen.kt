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
import team.holder.android.ui.openUrlExternally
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
fun GitSyncScreen(project: HolderProject, onBack: () -> Unit, onSetUpSync: () -> Unit, onOpenContributors: () -> Unit) {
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
    // Signed in to GitHub as an account that can't add devices to the repository: registering
    // this device can only fail, so only the key request is offered. GitHub's answer decides;
    // until it comes, or if it can't be had, the owner's name in the URL does.
    val githubStatus by GitHubConnection.statusFlow.collectAsState()
    val connectedLogin = (githubStatus as? GitHubStatus.Connected)?.login
    // Loaded here too: a notification can open this screen before any other has loaded it.
    LaunchedEffect(Unit) { runCatching { GitHubConnection.status(context) } }
    var repositoryAccess by remember(project.projectId) { mutableStateOf<RepositoryAccess?>(null) }
    LaunchedEffect(connectedLogin, githubOwnerRepo) { repositoryAccess = null }
    // Asked again on returning to the page and after each sync GitHub refused: the owner may
    // have removed or re-invited this account meanwhile. The last answer stays until the next.
    var accessCheck by remember(project.projectId) { mutableIntStateOf(0) }
    LaunchedEffect(connectedLogin, githubOwnerRepo, accessCheck) {
        val (owner, repo) = githubOwnerRepo ?: return@LaunchedEffect
        if (connectedLogin == null) return@LaunchedEffect
        (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value?.let { repositoryAccess = it }
    }
    val signedInAsSomeoneElse = githubOwnerRepo != null && connectedLogin != null &&
        !canAddDevices(repositoryAccess, connectedLogin, githubOwnerRepo.first)

    // Other devices' requests, for an account that can add them: a line here, added on Contributors.
    var otherRequests by remember(project.projectId) { mutableStateOf<List<DeviceRequestIssue>>(emptyList()) }
    // Read again on returning to the page, as after adding one on Contributors.
    var otherRequestsReload by remember(project.projectId) { mutableIntStateOf(0) }
    LaunchedEffect(repositoryAccess, githubOwnerRepo, otherRequestsReload) {
        // Never shown against another repository: issue numbers are per repository.
        if (otherRequests.any { it.repository != githubOwnerRepo?.let { (o, r) -> "$o/$r" } }) otherRequests = emptyList()
        val (owner, repo) = githubOwnerRepo ?: return@LaunchedEffect
        if (repositoryAccess != RepositoryAccess.Admin) return@LaunchedEffect
        // A failed reload keeps the rows shown, so a retry stays possible during an outage.
        (GitHubConnection.openDeviceRequests(context, owner, repo) as? GitHubResult.Success)?.value?.let { otherRequests = it }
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
            .onSuccess {
                syncStatus = it
                if (it.lastSyncError?.let(::syncErrorKind)?.offersRegisterDevice == true) accessCheck++
            }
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
        otherRequestsReload++
        accessCheck++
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
                Text("Currently, \"${project.name}\" is stored only on this device. To get the most out of Holder, set up sync.")
                Text(
                    "Sync keeps a copy safe if you lose your phone, lets you invite family or friends to contribute, and lets " +
                        "you work on your project from your computer too, where there are more tools for exploring it.",
                    modifier = Modifier.padding(top = 12.dp),
                )
                Button(onClick = onSetUpSync, enabled = !isBusy, modifier = Modifier.padding(top = 16.dp)) { Text("Set up sync") }
            }
            syncStatus?.takeUnless { currentRemoteUrl.isNullOrBlank() }?.let { status ->
                val lostAccess = signedInAsSomeoneElse && githubOwnerRepo != null &&
                    lostAccessToRepository(repositoryAccess, status)
                // Removed, nothing here can fix it: no key to register, no request to send.
                val lastErrorKind = status.lastSyncError?.let(::syncErrorKind).takeUnless { lostAccess }
                val line = if (lostAccess) {
                    SyncStatusLine("Holder can't reach ${githubOwnerRepo?.first}'s repository any more.", needsYou = true)
                } else {
                    syncStatusLine(status, nowSeconds, backgroundSync)
                }
                Text(
                    line.text,
                    style = MaterialTheme.typography.bodyLarge,
                    color = if (line.needsYou) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface,
                )
                if (lostAccess) {
                    val owner = githubOwnerRepo?.first
                    Text(
                        "$owner may have removed you from the project, or deleted its repository. The cards already on " +
                            "this phone stay here, but they won't sync. If you think this is a mistake, ask $owner.",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.padding(top = 4.dp),
                    )
                    // GitHub hides the repository until a new invitation is accepted, so its link stays here.
                    Text(
                        "If $owner has invited you again, accept on GitHub, then tap Sync now.",
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 8.dp),
                    )
                    TextButton(onClick = { openUrlExternally(context, "https://github.com/${githubOwnerRepo?.first}/${githubOwnerRepo?.second}/invitations") }) {
                        Text("Open the invitation on GitHub")
                    }
                    // GitHub can't always tell removal apart. Sync now asks again (see refreshSyncStatus):
                    // re-invited, or Holder given the repository again, the usual guidance comes back.
                }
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
                    if (signedInAsSomeoneElse && githubOwnerRepo != null && !lostAccess &&
                        (lastErrorKind?.offersRegisterDevice == true || requestPending)
                    ) {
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

                // Other devices waiting to be added: someone is waiting, so it shows here, and the
                // page where they're added is the project's Contributors.
                if (githubOwnerRepo != null && repositoryAccess == RepositoryAccess.Admin) {
                    deviceRequestsLine(otherRequests)?.let { line ->
                        HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(line, modifier = Modifier.weight(1f))
                            TextButton(onClick = onOpenContributors) { Text("Review") }
                        }
                    }
                }
            }
        }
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
