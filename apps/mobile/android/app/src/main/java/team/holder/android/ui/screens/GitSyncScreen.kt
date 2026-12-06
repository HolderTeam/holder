package team.holder.android.ui.screens

import android.content.ClipData
import android.content.ClipDescription
import android.os.PersistableBundle
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.isImeVisible
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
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
import androidx.compose.material3.OutlinedSecureTextField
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
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.ClipEntry
import androidx.compose.ui.platform.LocalClipboard
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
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
import team.holder.android.R
import team.holder.android.readSmallTextFile
import team.holder.android.shareFile
import team.holder.android.ui.shareDeviceKeyRequest
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.DeviceRequestStore
import team.holder.android.ui.DeviceRequestOffer
import team.holder.android.ui.addedCheck
import androidx.compose.runtime.mutableIntStateOf
import team.holder.android.git.github.DeviceRequestIssue
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.DeviceRequests
import team.holder.android.git.github.InviteResult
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

/** The device key section's own default visibility -- shown unprompted only when it looks
 * like the user might actually need to go paste it somewhere themselves: no remote configured
 * yet, or a non-GitHub remote that's never had a confirmed successful push/pull. A GitHub
 * remote never needs this (Holder registers that key automatically, see
 * GitHubConnection.ensureProjectRepo/registerDeployKey), and a non-GitHub remote that's
 * already synced successfully already has whatever key it needed in place. Neither case
 * should surface a regular, non-technical user's raw SSH key unprompted -- they can still
 * reveal it manually via the toggle either way. */
private fun defaultShowDeviceKey(remoteUrl: String?, syncStatus: GitSyncStatus?): Boolean {
    if (remoteUrl.isNullOrBlank()) return true
    if (parseGitHubOwnerRepo(remoteUrl) != null) return false
    val everSyncedOk = syncStatus?.let { it.lastSyncError == null && (it.lastPushAt != null || it.lastPullAt != null) } ?: false
    return !everSyncedOk
}

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun GitSyncScreen(project: HolderProject, onBack: () -> Unit) {
    var remoteUrlInput by remember(project.projectId) { mutableStateOf(project.gitRemoteUrl.orEmpty()) }
    var currentRemoteUrl by remember(project.projectId) { mutableStateOf(project.gitRemoteUrl) }
    var pubkeyLine by remember { mutableStateOf("") }
    var syncStatus by remember(project.projectId) { mutableStateOf<GitSyncStatus?>(null) }
    // Everything the screen's actions report goes to the output pane, so the controls stay put.
    val output = remember(project.projectId) { OutputLog() }
    var isBusy by remember { mutableStateOf(false) }
    val pinField = remember(project.projectId) { TextFieldState() }
    val pinInput = pinField.text.toString()
    var exportedToken by remember(project.projectId) { mutableStateOf<String?>(null) }
    val keyboard = LocalSoftwareKeyboardController.current
    val exportedTokenView = remember { BringIntoViewRequester() }
    var showDeviceKey by remember(project.projectId) { mutableStateOf(false) }
    // Once the user has explicitly toggled it themselves this screen visit, their choice wins
    // -- refreshSyncStatus() re-running after every Push/Pull/Sync action must never silently
    // flip it back closed on them mid-session just because a push finally succeeded.
    var deviceKeyManuallyToggled by remember(project.projectId) { mutableStateOf(false) }
    val scope = rememberCoroutineScope()
    val clipboard = LocalClipboard.current
    // sensitive: Android 13+ then hides the text in its "copied" preview and keyboard
    // clipboard suggestions. Older versions ignore the flag.
    fun copy(label: String, text: String, sensitive: Boolean = false) {
        val clip = ClipData.newPlainText(label, text)
        if (sensitive) {
            clip.description.extras = PersistableBundle().apply {
                putBoolean(ClipDescription.EXTRA_IS_SENSITIVE, true)
            }
        }
        scope.launch { clipboard.setClipEntry(ClipEntry(clip)) }
    }
    val context = LocalContext.current
    val githubOwnerRepo = currentRemoteUrl?.let(::parseGitHubOwnerRepo)
    // Shown once registering this device has failed: the owner may be someone else.
    var offerKeyRequest by remember(project.projectId) { mutableStateOf(false) }
    val otherDeviceRequest = remember(project.projectId) { TextFieldState() }
    val inviteLogin = remember(project.projectId) { TextFieldState() }
    val invitePassword = remember(project.projectId) { TextFieldState() }
    val focusManager = LocalFocusManager.current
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
        runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }
            .onSuccess {
                syncStatus = it
                if (!deviceKeyManuallyToggled) showDeviceKey = defaultShowDeviceKey(currentRemoteUrl, it)
            }
    }

    LaunchedEffect(project.projectId) {
        pubkeyLine = runCatching {
            // This project's own key, not a device-wide one -- most git hosts (GitHub
            // included) reject the same public key being registered as a deploy key on more
            // than one repository, so a shared key would only ever actually work for
            // whichever project registered it first.
            withContext(Dispatchers.IO) { GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(project.projectId)) }
        }.getOrElse { "Unavailable: ${it.message ?: it::class.java.simpleName}" }
        if (!deviceKeyManuallyToggled) showDeviceKey = defaultShowDeviceKey(currentRemoteUrl, syncStatus)
        refreshSyncStatus()
    }

    /** Runs [action] against [remote] (the saved remote unless given), first asking for local
     * network access if that remote needs it: without it, Android 17 drops the connection and
     * the action only fails after a long timeout. If access is refused, an action that needs
     * the connection ([stopIfBlocked]) is not run. What it reports goes to the output pane under
     * [label] (nothing for null), and [after] runs once it's done. */
    fun runAction(
        label: String,
        remote: String? = currentRemoteUrl,
        stopIfBlocked: Boolean = true,
        after: () -> Unit = {},
        action: suspend () -> Output?,
    ) {
        if (isBusy) return
        isBusy = true
        output.add(label, OutputKind.Progress, "Working…")
        scope.launch {
            val blocked = localNetwork.ensureAllowed(remote?.let(LocalNetworkAccess::hostOfGitRemote))
            if (blocked != null && stopIfBlocked) {
                output.add(label, Output.needsYou(blocked))
            } else {
                runCatching { withContext(Dispatchers.IO) { action() } }
                    .getOrElse { Output.needsYou("Failed.", it.message ?: it::class.java.simpleName) }
                    ?.let { output.add(label, it) }
                blocked?.let { output.add(label, Output.needsYou(it)) }
            }
            refreshSyncStatus()
            isBusy = false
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
            Row(modifier = Modifier.fillMaxWidth()) {
                Text("Sync", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
                if (isBusy) CircularProgressIndicator(modifier = Modifier.padding(4.dp))
            }
            syncStatus?.let { status ->
                Text("Last push: ${formatEpochSeconds(status.lastPushAt)} (${status.lastPushStatus ?: "none"})")
                Text("Last pull: ${formatEpochSeconds(status.lastPullAt)} (${status.lastPullStatus ?: "none"})")
                Text("Uncommitted changes: ${status.uncommittedChangesCount}, unpushed commits: ${status.unpushedCommitsCount}")
                val lastErrorKind = status.lastSyncError?.let(::syncErrorKind)
                status.lastSyncError?.let { raw ->
                    Text(
                        syncErrorSummary(syncErrorKind(raw)),
                        color = MaterialTheme.colorScheme.error,
                        modifier = Modifier.padding(top = 4.dp),
                    )
                    // The exact text, for diagnosing anything the summary doesn't explain.
                    Text(
                        raw,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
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
                    ) { Text("Register device with GitHub") }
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

            Row(modifier = Modifier.padding(top = 8.dp)) {
                Button(
                    enabled = !isBusy,
                    onClick = {
                        runAction("Push") {
                            val result = HolderNative.pushGit(project.projectId)
                            result.errorMessage?.let { Output.needsYou(statusText(result.status), it) } ?: Output.done(statusText(result.status))
                        }
                    },
                ) { Text("Push") }
                Button(
                    enabled = !isBusy,
                    onClick = {
                        runAction("Pull") {
                            val result = HolderNative.pullGit(project.projectId)
                            val text = statusText(result.status, conflictsSuffix(result.conflictsResolved))
                            result.errorMessage?.let { Output.needsYou(text, it) } ?: Output.done(text)
                        }
                    },
                    modifier = Modifier.padding(start = 8.dp),
                ) { Text("Pull") }
                Button(
                    enabled = !isBusy,
                    onClick = {
                        runAction("Sync") {
                            // A single forced pull-then-push operation, not two independent
                            // calls -- a failed pull always skips the push phase, so this can
                            // never push on top of a pull that didn't actually succeed.
                            syncNowOutput(HolderNative.gitSyncNow(project.projectId))
                        }
                    },
                    modifier = Modifier.padding(start = 8.dp),
                ) { Text("Sync now") }
            }

            HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))

            Text("Remote repository", style = MaterialTheme.typography.titleMedium)
            OutlinedTextField(
                value = remoteUrlInput,
                onValueChange = { remoteUrlInput = it },
                placeholder = { Text("ssh://git@host/path/repo.git") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
            )
            Row(modifier = Modifier.padding(top = 8.dp)) {
                Button(
                    enabled = !isBusy && remoteUrlInput.trim() != currentRemoteUrl.orEmpty(),
                    onClick = {
                        // Saving needs no connection, so it goes ahead either way; asking now
                        // means the first sync with a local remote can work.
                        val newRemote = remoteUrlInput.trim().ifEmpty { null }
                        runAction("Save", remote = newRemote, stopIfBlocked = false) {
                            val updated = HolderNative.updateProjectGitRemote(project.projectId, newRemote)
                            currentRemoteUrl = updated.gitRemoteUrl
                            // A changed remote is a fresh context -- re-derive the default
                            // rather than honoring a toggle choice made about the old one.
                            deviceKeyManuallyToggled = false
                            showDeviceKey = defaultShowDeviceKey(currentRemoteUrl, syncStatus)
                            Output.done("Remote saved.")
                        }
                    },
                ) { Text("Save") }
                Button(
                    enabled = !isBusy,
                    onClick = {
                        runAction("Test", remote = remoteUrlInput.trim()) {
                            val result = HolderNative.probeRemoteUrl(project.projectId, remoteUrlInput.trim())
                            result.errorMessage?.let { Output.needsYou(statusText(result.status), it) }
                                ?: Output.done(statusText(result.status))
                        }
                    },
                    modifier = Modifier.padding(start = 8.dp),
                ) { Text("Test connection") }
            }

            // GitHub lets only a personal repository's owner add deploy keys, so the owner's
            // Holder adds the keys of other devices: a collaborator's, or the owner's own laptop.
            // Hidden for an account that can't add them.
            if (githubOwnerRepo != null && !signedInAsSomeoneElse) {
                val (owner, repo) = githubOwnerRepo
                if (repositoryAccess == RepositoryAccess.Admin) {
                    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                    val encryptedProject = project.privacyMode == "encrypted_git"
                    Text("Invite someone", style = MaterialTheme.typography.titleMedium)
                    Text(
                        "Invite someone by their GitHub username, and send them this project. They accept on " +
                            "GitHub, open the file in Holder, then their Holder asks you to add their device." +
                            if (encryptedProject) " The file is locked with a password you send them separately." else "",
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 4.dp),
                    )
                    OutlinedTextField(
                        state = inviteLogin,
                        placeholder = { Text("GitHub username") },
                        lineLimits = TextFieldLineLimits.SingleLine,
                        modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
                    )
                    if (encryptedProject) {
                        OutlinedSecureTextField(
                            state = invitePassword,
                            label = { Text("Password for the file") },
                            supportingText = { Text("A few unrelated words are harder to guess than a short number.") },
                            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Done),
                            modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
                        )
                    }
                    Button(
                        enabled = !isBusy && inviteLogin.text.isNotBlank() &&
                            (!encryptedProject || invitePassword.text.isNotBlank()),
                        modifier = Modifier.padding(top = 8.dp),
                        onClick = {
                            val login = DeviceRequests.loginName(inviteLogin.text.toString())
                            val password = if (encryptedProject) invitePassword.text.toString() else ""
                            if (login == null) {
                                output.add("Invite", Output.needsYou("That isn't a GitHub username."))
                            } else {
                                runAction("Invite") {
                                    val invited = when (val result = GitHubConnection.inviteCollaborator(context, owner, repo, login)) {
                                        is GitHubResult.Success -> result.value
                                        is GitHubResult.Failure ->
                                            return@runAction Output.needsYou("Couldn't invite $login: ${githubErrorMessage(result.error)}")
                                    }
                                    val access = when (invited) {
                                        InviteResult.Invited -> "Invited $login."
                                        InviteResult.AlreadyCollaborator -> "$login can already push to $owner/$repo."
                                        InviteResult.GrantedPush -> "$login already had access to $owner/$repo, and can now push."
                                        InviteResult.NoSuchAccount -> return@runAction Output.needsYou("GitHub has no account called $login.")
                                    }
                                    // Sent only once they're invited, or already can push.
                                    val file = runCatching { HolderNative.exportRecoveryToken(project.projectId, password) }
                                        .getOrElse {
                                            return@runAction Output.needsYou(
                                                "$access Couldn't make the project's file, so nothing was sent.",
                                                it.message ?: it::class.java.simpleName,
                                            )
                                        }
                                    withContext(Dispatchers.Main) {
                                        // Otherwise the keyboard returns with the field's focus once the
                                        // share sheet closes.
                                        focusManager.clearFocus()
                                        keyboard?.hide()
                                        shareFile(
                                            context,
                                            fileName = "${project.name}.hrk",
                                            content = file.recoveryToken,
                                            chooserTitle = "Send ${project.name}",
                                            subject = "Holder project: ${project.name}",
                                            text = inviteText(project.name, owner, repo, invited, encryptedProject),
                                        )
                                        inviteLogin.clearText()
                                        invitePassword.clearText()
                                    }
                                    // An instruction more than output: it belongs in the flow itself, later.
                                    Output.done(
                                        access + if (encryptedProject) {
                                            " Send them the password some other way, such as by text or in person: " +
                                                "never with the file."
                                        } else {
                                            ""
                                        },
                                    )
                                }
                            }
                        },
                    ) { Text("Invite") }
                }
                HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                Text("Add another device", style = MaterialTheme.typography.titleMedium)
                Text(
                    "Paste a device key request, or another device's SSH public key, to let it sync " +
                        "with $owner/$repo. Only the repository's owner can add it.",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 4.dp),
                )
                if (repositoryAccess == RepositoryAccess.Admin) {
                    val repository = "$owner/$repo"
                    var autoApprove by remember(project.projectId, repository) {
                        mutableStateOf(DeviceRequestStore.autoApprove(context, project.projectId, repository))
                    }
                    Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Add collaborators' devices automatically")
                            Text(
                                "When someone who can push to $repository asks from their Holder, this phone adds " +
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
                    Text(
                        if (issue.request != null) "${issue.authorLogin} asks to add $device." else
                            "${issue.authorLogin}'s request #${issue.number} can't be read.",
                        modifier = Modifier.padding(top = 8.dp),
                    )
                    Row {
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
                            }) { Text("Add") }
                        }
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
                    }
                }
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

            HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))

            // Hidden by default once a GitHub remote or a working non-GitHub remote makes it
            // irrelevant (see defaultShowDeviceKey) -- most Holder users never set this up by
            // hand and shouldn't be shown a raw SSH key unprompted. Someone who does need it
            // (a from-scratch manual/non-GitHub remote) gets it shown automatically instead of
            // having to find this toggle at all; everyone else can still reveal it here.
            TextButton(onClick = {
                deviceKeyManuallyToggled = true
                showDeviceKey = !showDeviceKey
            }) { Text(if (showDeviceKey) "Hide device key" else "See device key") }
            if (showDeviceKey) {
                Text(
                    "If you used Holder's automatic setup for Project Sync, you can safely ignore the " +
                        "advanced technical details below.",
                    style = MaterialTheme.typography.bodySmall,
                )
                Text(
                    "The following text is this device's SSH key for this project. It is used as a " +
                        "deploy key for the project's remote repository. You only need it if you're " +
                        "configuring Git yourself.",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 8.dp),
                )
                Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                    Text(
                        pubkeyLine,
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.weight(1f),
                    )
                    IconButton(onClick = { copy("Public key", pubkeyLine) }) {
                        Icon(painterResource(R.drawable.ic_copy), contentDescription = "Copy public key")
                    }
                }
                TextButton(
                    enabled = pubkeyLine.isNotBlank(),
                    onClick = { shareKeyRequest() },
                ) { Text("Send device key request") }
            }

            if (project.privacyMode == "encrypted_git") {
                HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))

                Text("Encryption recovery", style = MaterialTheme.typography.titleMedium)
                Text(
                    "This project's cards are encrypted. Export a password-protected recovery key " +
                        "and keep it somewhere safe -- it's the only way to read this project's " +
                        "cards on another device.",
                    style = MaterialTheme.typography.bodySmall,
                )
                fun exportKey() {
                    if (isBusy || pinInput.isBlank()) return
                    isBusy = true
                    exportedToken = null
                    output.add("Export recovery key", OutputKind.Progress, "Working…")
                    scope.launch {
                        runCatching {
                            withContext(Dispatchers.IO) {
                                HolderNative.exportRecoveryToken(project.projectId, pinInput)
                            }
                        }.fold(
                            onSuccess = {
                                exportedToken = it.recoveryToken
                                // The password's keyboard would otherwise cover the key.
                                keyboard?.hide()
                                output.add("Export recovery key", Output.done("Exported."))
                            },
                            onFailure = {
                                output.add(
                                    "Export recovery key",
                                    Output.needsYou("Couldn't export the recovery key.", it.message ?: it::class.java.simpleName),
                                )
                            },
                        )
                        isBusy = false
                    }
                }
                // Typing the PIN brings up the keyboard: keep Export in view above it.
                val exportButtonView = remember { BringIntoViewRequester() }
                var pinFocused by remember { mutableStateOf(false) }
                val keyboardUp = WindowInsets.isImeVisible
                // Again after each keystroke: the secure field brings its own cursor into view
                // as the text changes, which would otherwise scroll Export back under the keyboard.
                LaunchedEffect(keyboardUp, pinFocused, pinInput) {
                    if (keyboardUp && pinFocused) exportButtonView.bringIntoView()
                }
                OutlinedSecureTextField(
                    state = pinField,
                    label = { Text("Password") },
                    // Advice, not a rule: the person chooses how strong a password their project needs.
                    supportingText = {
                        Text(
                            "Note: Longer passwords offer better protection. A few unrelated words are " +
                                "harder to guess than a short number. For added security, share the " +
                                "password separately, such as by phone.",
                        )
                    },
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Done),
                    onKeyboardAction = { exportKey() },
                    modifier = Modifier.fillMaxWidth().padding(top = 8.dp).onFocusChanged { pinFocused = it.isFocused },
                )
                Button(
                    enabled = !isBusy && pinInput.isNotBlank(),
                    modifier = Modifier.padding(top = 8.dp).bringIntoViewRequester(exportButtonView),
                    onClick = { exportKey() },
                ) { Text("Export recovery key") }

                exportedToken?.let { token ->
                    LaunchedEffect(token) { exportedTokenView.bringIntoView() }
                    Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp).bringIntoViewRequester(exportedTokenView)) {
                        // Nobody reads the key: it's for copying. At most eight lines tall, scrolling
                        // inside for anyone who wants to see the rest.
                        val keyStyle = MaterialTheme.typography.bodySmall
                        val eightLines = with(LocalDensity.current) { (keyStyle.lineHeight * 8).toDp() }
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .border(1.dp, MaterialTheme.colorScheme.outlineVariant, MaterialTheme.shapes.small)
                                .padding(8.dp)
                                .heightIn(max = eightLines)
                                .verticalScroll(rememberScrollState()),
                        ) {
                            Text(token, style = keyStyle)
                        }
                        IconButton(onClick = { copy("Recovery key", token, sensitive = true) }) {
                            Icon(painterResource(R.drawable.ic_copy), contentDescription = "Copy recovery key")
                        }
                    }
                    // The same file desktop writes, which Holder on another device opens.
                    Button(
                        modifier = Modifier.padding(top = 8.dp),
                        onClick = {
                            shareFile(
                                context,
                                fileName = "${project.name}-recovery.hrk",
                                content = token,
                                chooserTitle = "Send recovery key",
                                subject = "Holder recovery key for ${project.name}",
                                text = "Open the attached file with Holder. I'll give you the password separately.",
                            )
                        },
                    ) { Text("Send as file") }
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

/** What goes with a project's file to the person invited: their steps, in order. */
internal fun inviteText(projectName: String, owner: String, repo: String, invited: InviteResult, encrypted: Boolean): String {
    val steps = listOfNotNull(
        if (invited == InviteResult.Invited) "Accept the invitation: https://github.com/$owner/$repo/invitations" else null,
        "Open the attached file in Holder." + if (encrypted) " I'll send you its password separately." else "",
    )
    val numbered = if (steps.size == 1) steps.single() else steps.mapIndexed { i, step -> "${i + 1}. $step" }.joinToString("\n")
    return "I've shared my Holder project \"$projectName\" with you.\n$numbered"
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
