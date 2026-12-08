package team.holder.android.ui.screens

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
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
import androidx.compose.foundation.text.input.rememberTextFieldState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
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
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderSettings
import team.holder.android.HolderProject
import team.holder.android.RecoveryTokenImportGlobalResult
import team.holder.android.git.github.GitHubBackfill
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.canAddDevices
import team.holder.android.ui.DeviceRequestOffer
import team.holder.android.ui.addedCheck
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.OpenedFile
import team.holder.android.contract.RecoveryTokenInvalidException
import team.holder.android.readSmallTextFile
import team.holder.android.ui.GitHubBackfillDialog
import team.holder.android.ui.shareDeviceKeyRequest
import team.holder.android.ui.githubCheckFailureReason
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.openUrlExternally
import team.holder.android.ui.rememberSyncNotificationPermissionRequest

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun RecoverProjectScreen(
    onBack: () -> Unit,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    initialToken: String? = null,
    onOpenProject: (String) -> Unit = {},
) {
    val context = LocalContext.current
    val showDetails by HolderSettings.showSyncDetails(context).collectAsState(initial = false)
    val pinField = rememberTextFieldState()
    val pin = pinField.text.toString()
    val keyboard = LocalSoftwareKeyboardController.current
    // Typing the PIN or the key brings up the keyboard: keep Import in view above it.
    val importButtonView = remember { BringIntoViewRequester() }
    var typing by remember { mutableStateOf(false) }
    val keyboardUp = WindowInsets.isImeVisible
    // Again after each PIN keystroke: the secure field brings its own cursor into view as the
    // text changes, which would otherwise scroll Import back under the keyboard.
    LaunchedEffect(keyboardUp, typing, pin) {
        if (keyboardUp && typing) importButtonView.bringIntoView()
    }
    // initialToken comes from opening a .holder file directly (see OpenFileActivity) rather than
    // pasting one by hand -- seeded once, an editable starting value. Saveable, so rotating the
    // phone keeps it: the opened file is handled only once.
    var token by rememberSaveable { mutableStateOf(initialToken.orEmpty()) }
    // A key from a file is shown only on request: it's there to check, not to read.
    var showKey by rememberSaveable { mutableStateOf(initialToken.isNullOrBlank()) }
    var isBusy by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<RecoveryTokenImportGlobalResult?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    // Mutable copies of result's own pullStatus/pullError -- updated in place after a
    // successful device-registration retry below, so the "Pull: ..." line reflects the
    // latest attempt without needing a second HolderNative.importRecoveryTokenGlobal call.
    var pullStatus by remember { mutableStateOf<String?>(null) }
    var pullError by remember { mutableStateOf<String?>(null) }

    // GITHUB_INTEGRATION_ANDROID_PLAN.md's wiring point 3: only meaningful once a pull has
    // actually failed against a github.com remote -- null otherwise, including the entire
    // happy path where the pull just succeeds. Deliberately does not gate on
    // GitHubConnection's connection status the way New Project's checkbox does (see the
    // plan's "Contrast with point 2" note): a device recovering a GitHub-backed project has
    // no alternative, so this section discovers and drives a GitHub connection from a cold
    // start rather than requiring one already exist.
    var githubOwnerRepo by remember { mutableStateOf<Pair<String, String>?>(null) }
    var githubStatus by remember { mutableStateOf<GitHubStatus?>(null) }
    var githubBusy by remember { mutableStateOf(false) }
    // Advanced by each recovery run and by Cancel. A run stops at its next step once this has
    // moved on, so Cancel also works during the status check before Connect exists.
    var githubRun by remember { mutableStateOf(0) }
    var githubError by remember { mutableStateOf<String?>(null) }
    // Set only for GitHubError.RepositoryNotAccessible -- the friendly recovery route the
    // plan's "Selective-repository installations" section designed: a direct link to where
    // the user grants access, rather than just a generic error message.
    var githubActionUrl by remember { mutableStateOf<String?>(null) }
    // Non-null only while the one-time "sync your existing projects?" offer is showing --
    // see GitHubBackfill.checkAndMarkOfferedOnce, called from continueGithubRecovery below.
    var backfillCandidates by remember { mutableStateOf<List<HolderProject>?>(null) }
    // Signed in as someone other than the repository's owner: only the owner can add this
    // device, so the screen offers a device key request instead of registering.
    var someoneElsesRepository by remember { mutableStateOf(false) }
    // GitHub's answer on what the signed-in account may do with the repository.
    var githubAccess by remember { mutableStateOf<RepositoryAccess?>(null) }
    val chooseKeyFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        when (val opened = runCatching { readSmallTextFile(context, uri) }.getOrNull()?.let(OpenedFile::of)) {
            is OpenedFile.RecoveryKey -> {
                token = opened.text
                showKey = false
                error = null
            }
            // Never leave an earlier key ready to import in place of the one chosen.
            null -> {
                token = ""
                error = "Couldn't read that file."
            }
            is OpenedFile.DeviceRequest -> {
                token = ""
                error = "That file is a device request, not a recovery key. Open it from your Files or email app."
            }
            is OpenedFile.Refused -> {
                token = ""
                error = opened.reason
            }
            OpenedFile.NotAMessage -> {
                token = ""
                error = "That file isn't a Holder recovery key."
            }
        }
    }

    val scope = rememberCoroutineScope()

    suspend fun shareRequest(projectId: String, owner: String, repo: String) {
        val name = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrNull()
            ?.firstOrNull { it.projectId == projectId }?.name ?: repo
        runCatching { shareDeviceKeyRequest(context, projectId, name, owner to repo) }
            .onFailure { githubError = "Couldn't send the request: ${it.message ?: it::class.java.simpleName}" }
    }
    val requestNotificationPermission = rememberSyncNotificationPermissionRequest()

    /** Registers this device's key against [owner]/[repo] and retries the pull -- the
     * "register device → resync" half of the plan's authorize → install → register →
     * resync chain. Only reached once [githubStatus] is already [GitHubStatus.Connected]. */
    suspend fun registerAndRetryPull(projectId: String, owner: String, repo: String) {
        when (val keyResult = GitHubConnection.registerDeployKey(context, projectId, owner, repo)) {
            is GitHubResult.Success -> {
                runCatching {
                    withContext(Dispatchers.IO) { HolderNative.pullGit(projectId) }
                }.onSuccess { retried ->
                    pullStatus = retried.status
                    pullError = retried.errorMessage
                }.onFailure { failure ->
                    // The deploy key really was registered at this point -- worth being
                    // explicit that this failure is something else, and worth actually
                    // showing what, rather than a swallowed-exception generic message.
                    githubError = "Registered this device, but the retry pull failed to run: " +
                        (failure.message ?: failure::class.java.simpleName)
                }
            }
            is GitHubResult.Failure -> {
                val failure = keyResult.error
                githubError = githubErrorMessage(failure)
                githubActionUrl = (failure as? GitHubError.RepositoryNotAccessible)?.installationSettingsUrl
            }
        }
    }

    /** The full authorize → install → register → resync chain from one call, driving
     * whatever the current status turns out to be -- see the plan's wiring point 3:
     * "authorize → install → register device → resync all happen on this one screen... no
     * detour through Settings." Checks status; if it's [GitHubStatus.NotConnected] or
     * [GitHubStatus.AuthorizationRequired], runs [GitHubConnection.connect] when [connect]
     * is set (a tap on Connect or Retry). Right after import it isn't: someone without
     * GitHub, or who doesn't own the repository, sends a device key request instead, so
     * sign-in waits to be chosen. Once [GitHubStatus.Connected], continues straight into
     * [registerAndRetryPull]. [GitHubStatus.InstallationRequired] is left alone here --
     * unlike Connect, "finish installing" opens a heavier one-time GitHub page and stays an
     * explicit tap (`GitHubRecoverySection`'s own button), so a stale/failed attempt here
     * never turns into a surprise repeated browser-switch on its own.
     *
     * One function, not two mutually-calling ones (an earlier draft tried a separate
     * startGithubConnect calling back into this) -- Kotlin local functions can't
     * forward-reference each other in a Composable body, and a single linear chain reads
     * more clearly here anyway. Called right after a GitHub-eligible import failure, and by
     * the explicit "check again"/"Retry" buttons alike. */
    suspend fun continueGithubRecovery(projectId: String, owner: String, repo: String, connect: Boolean = true) {
        val run = ++githubRun
        githubError = null
        githubActionUrl = null
        githubBusy = true

        val statusOutcome = runCatching { GitHubConnection.status(context) }
        if (run != githubRun) return
        var status = statusOutcome
            .onFailure { githubError = it.message ?: "Could not check GitHub status" }
            .getOrNull()
        githubStatus = status

        if (connect && (status is GitHubStatus.NotConnected || status is GitHubStatus.AuthorizationRequired)) {
            val connectOutcome = runCatching { GitHubConnection.connect(context, browserLauncher) }
            if (run != githubRun) return
            connectOutcome.onFailure { failure -> githubError = failure.message ?: "Could not connect to GitHub" }
            when (val connectResult = connectOutcome.getOrNull()) {
                is GitHubResult.Success -> {
                    status = connectResult.value
                    requestNotificationPermission()
                }
                is GitHubResult.Failure -> githubError = githubErrorMessage(connectResult.error)
                null -> {} // exception already recorded above
            }
            githubStatus = status
        }

        // GitHub says whether this account can add devices: the owner's name in the URL can be
        // an organisation's, or out of date after a rename.
        val access = if (status is GitHubStatus.Connected) {
            (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value
        } else {
            null
        }
        if (run != githubRun) return
        githubAccess = access
        if (status is GitHubStatus.Connected && !canAddDevices(access, status.login, owner)) {
            someoneElsesRepository = true
        } else if (status is GitHubStatus.Connected) {
            // Idempotent (no-ops after the first real time) -- see
            // GitHubBackfill.checkAndMarkOfferedOnce's doc comment on why it's safe and
            // correct to call this from every place a screen learns status is Connected,
            // not just one canonical trigger. The project being recovered right now is
            // never a candidate itself: it already has a remote configured by this point.
            GitHubBackfill.checkAndMarkOfferedOnce(context).let { eligible ->
                if (eligible.isNotEmpty()) backfillCandidates = eligible
            }
            registerAndRetryPull(projectId, owner, repo)
        }
        if (run == githubRun) githubBusy = false
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Import Project") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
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
            Text(
                "A recovery key allows you to open a project you created on another device, " +
                    "recover a project after losing or replacing a device, or open a project " +
                    "that someone has shared with you.",
                style = MaterialTheme.typography.bodySmall,
            )
            // A plain project's file holds no key, so it has no password.
            val plainFile = OpenedFile.isPlainProjectFile(token)
            val fromFile = !showKey && token.isNotBlank()
            Text(
                when {
                    fromFile && plainFile -> "Import the project in this file onto this device."
                    fromFile -> "Enter the password you were given with this file to import the project onto this device."
                    else -> "Paste the recovery key below, or choose its file, and enter its password if it has one, " +
                        "to import the project onto this device."
                },
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 8.dp),
            )
            if (!plainFile) {
                OutlinedSecureTextField(
                    state = pinField,
                    label = { Text("Password") },
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Next),
                    modifier = Modifier.fillMaxWidth().padding(top = 16.dp).onFocusChanged { typing = it.isFocused },
                )
            }
            if (fromFile) {
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 8.dp)) {
                    Text("Project file ready to import.", modifier = Modifier.weight(1f))
                    TextButton(onClick = { showKey = true }) { Text("Show its contents") }
                }
            } else OutlinedTextField(
                value = token,
                onValueChange = { token = it },
                label = { Text("Recovery key") },
                textStyle = MaterialTheme.typography.bodySmall,
                // Done closes the keyboard, so Import below the field is in view.
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { keyboard?.hide() }),
                // A real token is long enough (a few hundred bytes of JSON/base64) that
                // without a height cap this field grows to fit all of it, pushing Recover
                // -- and everything below it -- off screen. Capped and internally
                // scrollable instead; the field's own drag-to-scroll still works normally.
                modifier = Modifier.fillMaxWidth().padding(top = 8.dp).heightIn(max = 160.dp)
                    .onFocusChanged { typing = it.isFocused },
            )
            // Some file apps can't hand a .holder file to Holder; the system picker can.
            TextButton(onClick = { chooseKeyFile.launch(arrayOf("*/*")) }) { Text("Choose file…") }
            Button(
                enabled = !isBusy && (plainFile || pin.isNotBlank()) && token.isNotBlank(),
                modifier = Modifier.padding(top = 16.dp).bringIntoViewRequester(importButtonView),
                onClick = {
                    if (!isBusy) {
                        isBusy = true
                        error = null
                        result = null
                        githubOwnerRepo = null
                        githubStatus = null
                        githubError = null
                        someoneElsesRepository = false
                        githubAccess = null
                        scope.launch {
                            runCatching {
                                withContext(Dispatchers.IO) {
                                    HolderNative.importRecoveryTokenGlobal(if (plainFile) "" else pin, token)
                                }
                            }.fold(
                                onSuccess = { imported ->
                                    result = imported
                                    pullStatus = imported.pullStatus
                                    pullError = imported.pullError
                                    // Eligible for GitHub device-registration only once a pull
                                    // was actually attempted against a real remote and failed
                                    // -- the happy path (pullStatus == "succeeded") and the
                                    // no-remote-hint path both skip this entirely.
                                    if (imported.remoteHintPresent && imported.remoteConfigured &&
                                        imported.pullStatus != "succeeded"
                                    ) {
                                        val remoteUrl = runCatching {
                                            withContext(Dispatchers.IO) { HolderNative.listProjects() }
                                        }.getOrNull()?.firstOrNull { it.projectId == imported.projectId }?.gitRemoteUrl
                                        val ownerRepo = remoteUrl?.let(::parseGitHubOwnerRepo)
                                        if (ownerRepo != null) {
                                            githubOwnerRepo = ownerRepo
                                            continueGithubRecovery(imported.projectId, ownerRepo.first, ownerRepo.second, connect = false)
                                        }
                                    }
                                },
                                onFailure = {
                                    error = if (it is RecoveryTokenInvalidException && plainFile) {
                                        "That project file is damaged. Ask for a new one."
                                    } else if (it is RecoveryTokenInvalidException) {
                                        "That password doesn't open this recovery key, or the key is damaged. " +
                                            "Check the password, or ask for a new key."
                                    } else {
                                        it.message ?: it::class.java.simpleName
                                    }
                                },
                            )
                            isBusy = false
                        }
                    }
                },
            ) { Text("Import") }

            if (isBusy) {
                CircularProgressIndicator(modifier = Modifier.padding(top = 16.dp))
            }
            error?.let {
                Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 16.dp))
            }
            result?.let { r ->
                var name by remember(r.projectId) { mutableStateOf<String?>(null) }
                // The project as it is now: an older key can leave in place a remote it doesn't name.
                // Null until known: never "kept on this phone only" from a guess.
                var hasRemote by remember(r.projectId) { mutableStateOf<Boolean?>(null) }
                LaunchedEffect(r.projectId) {
                    runCatching { withContext(Dispatchers.IO) { HolderNative.getProject(r.projectId) } }.getOrNull()?.let {
                        name = it.name
                        hasRemote = !it.gitRemoteUrl.isNullOrBlank()
                    }
                }
                val called = name?.let { "\"$it\"" } ?: "The project"
                val synced = pullStatus == "succeeded"
                Column(modifier = Modifier.padding(top = 16.dp)) {
                    Text(
                        if (r.projectCreated) "$called is on this phone." else "The key for ${name?.let { "\"$it\"" } ?: "this project"} was imported again.",
                        style = MaterialTheme.typography.titleMedium,
                    )
                    val summary = when {
                            hasRemote == null -> null
                            hasRemote == false -> "It's kept on this phone only."
                            !r.remoteHintPresent -> "It syncs as it did before."
                            !r.remoteConfigured -> "Holder couldn't set up syncing for it."
                            synced -> "Its cards are here, and it syncs."
                            githubOwnerRepo != null && r.projectCreated -> "Its cards arrive once this device can sync. See below."
                            githubOwnerRepo != null -> "It syncs again once this device can. See below."
                            else -> "It couldn't sync yet."
                        }
                    summary?.let {
                        Text(
                            it,
                            color = if (r.remoteHintPresent && !r.remoteConfigured) MaterialTheme.colorScheme.error else Color.Unspecified,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                    }
                    // What happened underneath, for anyone troubleshooting.
                    if (showDetails && r.remoteHintPresent) {
                        Text(
                            "Remote: " + (if (r.remoteConfigured) "configured" else "failed" + (r.remoteError?.let { " -- $it" } ?: "")) +
                                "\nPull: $pullStatus" + (pullError?.let { " -- $it" } ?: ""),
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                    }
                    // A project new to this phone opens once its cards are here; one already here can open now.
                    // A pull that succeeded is enough on its own, even if the project couldn't be read.
                    if (synced || (hasRemote != null && (hasRemote == false || !r.remoteHintPresent || !r.projectCreated))) {
                        Button(onClick = { onOpenProject(r.projectId) }, modifier = Modifier.padding(top = 12.dp)) {
                            Text(name?.let { "Open \"$it\"" } ?: "Open project")
                        }
                    }
                }

                val ownerRepo = githubOwnerRepo
                if (ownerRepo != null && pullStatus != "succeeded") {
                    val (owner, repo) = ownerRepo

                    // Unlike SyncSettingsScreen, this screen drives its own multi-step recovery
                    // chain (continueGithubRecovery) rather than just mirroring GitHubConnection
                    // .statusFlow directly -- so it watches that Flow itself here, and re-runs
                    // the chain once when it sees Connected arrive while still waiting on
                    // installation. MainActivity forwards the Setup URL return (see
                    // onFinishSetup below) into GitHubConnectionCoordinator, which is what
                    // actually updates statusFlow -- this effect is just what turns that
                    // update into finishing recovery, with no second button to press.
                    val coordinatorStatus by GitHubConnection.statusFlow.collectAsState()
                    LaunchedEffect(coordinatorStatus) {
                        if (githubStatus is GitHubStatus.InstallationRequired && coordinatorStatus is GitHubStatus.Connected) {
                            continueGithubRecovery(r.projectId, owner, repo)
                        }
                    }

                    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                    if (someoneElsesRepository) {
                        Text("GitHub sync", style = MaterialTheme.typography.titleMedium)
                        Text(
                            "This repository belongs to $owner, so only they can add this device. " +
                                "Send them a device key request to add from their Holder.",
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(top = 4.dp),
                        )
                        DeviceRequestOffer(r.projectId, owner, repo, githubAccess, onAdded = {
                            val retried = runCatching { withContext(Dispatchers.IO) { HolderNative.pullGit(r.projectId) } }
                                .onSuccess { retried ->
                                    pullStatus = retried.status
                                    pullError = retried.errorMessage
                                }
                                .getOrNull()
                            addedCheck(retried?.status == "succeeded", retried?.errorMessage)
                        })
                        Button(
                            modifier = Modifier.padding(top = 8.dp),
                            onClick = {
                                githubError = null
                                scope.launch { shareRequest(r.projectId, owner, repo) }
                            },
                        ) { Text("Send device key request") }
                        githubError?.let {
                            Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 4.dp))
                        }
                    } else GitHubRecoverySection(
                        status = githubStatus,
                        busy = githubBusy,
                        error = githubError,
                        actionUrl = githubActionUrl,
                        onConnect = { scope.launch { continueGithubRecovery(r.projectId, owner, repo) } },
                        onCancel = {
                            githubRun++
                            githubBusy = false
                            scope.launch { GitHubConnection.cancelConnect() }
                        },
                        onOpenUrl = { url -> openUrlExternally(context, url) },
                        onFinishSetup = { installUrl ->
                            scope.launch {
                                val state = GitHubConnection.beginInstallationReturn()
                                openUrlExternally(context, "$installUrl/installations/new?state=$state")
                            }
                        },
                        onCheckInstallation = { scope.launch { continueGithubRecovery(r.projectId, owner, repo) } },
                        onRetry = { scope.launch { continueGithubRecovery(r.projectId, owner, repo) } },
                    )
                    if (!someoneElsesRepository) {
                        Text(
                            "No GitHub account, or someone else owns this repository? Send its owner a " +
                                "device key request instead.",
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(top = 16.dp),
                        )
                        TextButton(onClick = { scope.launch { shareRequest(r.projectId, owner, repo) } }) {
                            Text("Send device key request")
                        }
                    }

                    backfillCandidates?.let { candidates ->
                        GitHubBackfillDialog(
                            projects = candidates,
                            onFinished = { backfillCandidates = null },
                        )
                    }
                }
            }
        }
    }
}

/**
 * The device-registration half of GITHUB_INTEGRATION_ANDROID_PLAN.md's wiring point 3:
 * authorize (if needed) -> finish installing (if needed) -> register this device -> retry
 * the pull, all from this one section. [status] null means "not checked yet" (shown as a
 * brief loading state, not a fifth [GitHubStatus]); [RecoverProjectScreen] only shows this
 * section at all once it already knows the failed remote is a GitHub one.
 */
@Composable
private fun GitHubRecoverySection(
    status: GitHubStatus?,
    busy: Boolean,
    error: String?,
    actionUrl: String?,
    onConnect: () -> Unit,
    onCancel: () -> Unit,
    onOpenUrl: (String) -> Unit,
    onFinishSetup: (String) -> Unit,
    onCheckInstallation: () -> Unit,
    onRetry: () -> Unit,
) {
    Text("GitHub sync", style = MaterialTheme.typography.titleMedium)
    Text(
        when (status) {
            null -> "Checking GitHub..."
            GitHubStatus.NotConnected, is GitHubStatus.AuthorizationRequired ->
                "This project syncs through GitHub. If the repository is yours, connect your " +
                    "GitHub account to add this device."
            is GitHubStatus.InstallationRequired ->
                "Signed in to GitHub -- one more step is needed before this device can sync."
            is GitHubStatus.Connected -> "Registering this device with GitHub..."
            is GitHubStatus.Unchecked ->
                "Your GitHub sign-in is saved, but Holder couldn't check it " +
                    "(${githubCheckFailureReason(status.reason)}). Retry once you're online."
        },
        style = MaterialTheme.typography.bodySmall,
        modifier = Modifier.padding(top = 4.dp),
    )
    error?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 4.dp)) }

    when {
        busy -> Row(modifier = Modifier.padding(top = 12.dp)) {
            CircularProgressIndicator()
            TextButton(onClick = onCancel) { Text("Cancel sign-in") }
        }
        status == null -> {}
        status is GitHubStatus.InstallationRequired -> {
            Button(onClick = { onFinishSetup(status.installUrl) }, modifier = Modifier.padding(top = 8.dp)) {
                Text("Finish installing Holder Project Setup")
            }
            TextButton(onClick = onCheckInstallation) { Text("Check installation") }
        }
        status is GitHubStatus.NotConnected || status is GitHubStatus.AuthorizationRequired ->
            Button(onClick = onConnect, modifier = Modifier.padding(top = 8.dp)) { Text("Connect to GitHub") }
        status is GitHubStatus.Unchecked -> TextButton(onClick = onRetry) { Text("Retry") }
        actionUrl != null -> {
            // Connected, but registration hit GitHubError.RepositoryNotAccessible -- the
            // friendly recovery route: a direct link to grant access, not just a retry.
            Button(onClick = { onOpenUrl(actionUrl) }, modifier = Modifier.padding(top = 8.dp)) {
                Text("Grant access on GitHub")
            }
            TextButton(onClick = onRetry) { Text("Retry") }
        }
        error != null ->
            // Connected, but the last registration/retry attempt itself failed for some
            // other reason (rate limited, network error, ...) -- offer a plain retry.
            TextButton(onClick = onRetry) { Text("Retry") }
        else -> {}
    }
}
