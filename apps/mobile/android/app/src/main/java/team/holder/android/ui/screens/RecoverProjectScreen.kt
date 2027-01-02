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
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderSettings
import team.holder.android.HolderProject
import team.holder.android.RecoveryTokenImportGlobalResult
import team.holder.android.git.github.GitHubBackfill
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.OpenedFile
import team.holder.android.contract.ConflictException
import team.holder.android.contract.RecoveryTokenInvalidException
import team.holder.android.readSmallTextFile
import team.holder.android.sync.syncNow
import team.holder.android.ui.GitHubBackfillDialog
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.githubCheckFailureReason
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.openUrlExternally
import team.holder.android.ui.rememberLocalNetworkPermission
import team.holder.android.ui.rememberSyncNotificationPermissionRequest

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun RecoverProjectScreen(
    onBack: () -> Unit,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    initialToken: String? = null,
    onOpenProject: (String) -> Unit = {},
    // "I already use Holder": the file is for the person's own Home, which becomes this phone's.
    asHome: Boolean = false,
) {
    val context = LocalContext.current
    val showDetails by HolderSettings.showSyncDetails(context).collectAsState(initial = false)
    val pinField = rememberTextFieldState()
    val pin = pinField.text.toString()
    val keyboard = LocalSoftwareKeyboardController.current
    val focusManager = LocalFocusManager.current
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

    // Set once a pull has failed against a github.com remote: the project is there, but this
    // account isn't signed in, or hasn't accepted its invitation yet. Null otherwise, including
    // the whole happy path, where the import's own pull brings the cards.
    var githubOwnerRepo by remember { mutableStateOf<Pair<String, String>?>(null) }
    var githubStatus by remember { mutableStateOf<GitHubStatus?>(null) }
    var githubBusy by remember { mutableStateOf(false) }
    // Advanced by each recovery run and by Cancel. A run stops at its next step once this has
    // moved on, so Cancel also works during the status check before Connect exists.
    var githubRun by remember { mutableStateOf(0) }
    var githubError by remember { mutableStateOf<String?>(null) }
    // Where the repository's own owner lets Holder use it, when GitHub says it may not yet.
    var githubActionUrl by remember { mutableStateOf<String?>(null) }
    // Non-null only while the one-time "sync your existing projects?" offer is showing --
    // see GitHubBackfill.projectsToOfferOnce, called once signed in, or once a Home is in use here.
    var backfillCandidates by remember { mutableStateOf<List<HolderProject>?>(null) }
    // Outlasts turning the phone, so that an offer nobody has answered yet comes back.
    var mayOffer by rememberSaveable { mutableStateOf(false) }
    // On its own, so that no sync waits for GitHub's answer.
    LaunchedEffect(mayOffer) {
        if (mayOffer) backfillCandidates = GitHubBackfill.toOfferIfConnected(context).ifEmpty { null }
    }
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

    // Null until the imported Home has its cards and could be tried.
    var homeOutcome by remember { mutableStateOf<Result<Unit>?>(null) }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)
    LaunchedEffect(result, pullStatus) {
        val imported = result ?: return@LaunchedEffect
        if (!asHome || pullStatus != "succeeded") return@LaunchedEffect
        val used = runCatching {
            withContext(Dispatchers.IO) {
                try {
                    HolderNative.useProjectAsHome(imported.projectId)
                } catch (used: ConflictException) {
                    // Left as it was found: a second Home among the projects would only confuse.
                    if (imported.projectCreated) runCatching { HolderNative.deleteProject(imported.projectId) }
                    throw used
                }
            }
        }
        homeOutcome = used.map { }
        if (used.isSuccess) {
            mayOffer = true
            val projects = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrDefault(emptyList())
            syncNow(projects, localNetwork)
        }
    }

    // Not inside the steps below: they go away once the cards are here.
    backfillCandidates?.let { candidates ->
        GitHubBackfillDialog(
            projects = candidates,
            onFinished = {
                backfillCandidates = null
                scope.launch { GitHubBackfill.markOffered(context) }
            },
        )
    }

    val requestNotificationPermission = rememberSyncNotificationPermissionRequest()

    /** Fetches the project's cards, giving GitHub a moment: access it has just given can take a
     * few seconds to work. */
    suspend fun pull(projectId: String) {
        for (wait in listOf(0L, 3_000L)) {
            delay(wait)
            runCatching { withContext(Dispatchers.IO) { HolderNative.pullGit(projectId) } }
                .onSuccess { pulled ->
                    pullStatus = pulled.status
                    pullError = pulled.errorMessage
                }
                .onFailure { pullError = it.message ?: it::class.java.simpleName }
            if (pullStatus == "succeeded") return
        }
        githubError = cardsNotFetchedText(pullError)
    }

    /** Takes someone from the imported file to its cards: signs in when [connect] is set (a tap on
     * Sign in), accepts their invitation, then pulls. Right after the import it isn't set, so the
     * browser never opens by surprise. Joining needs only the sign-in: Holder's app is on the
     * repository already, through its owner. */
    suspend fun joinAndPull(projectId: String, owner: String, repo: String, connect: Boolean) {
        val run = ++githubRun
        githubError = null
        githubActionUrl = null
        githubBusy = true
        try {
            var status = GitHubConnection.status(context)
            if (run != githubRun) return
            githubStatus = status
            if (connect && (status is GitHubStatus.NotConnected || status is GitHubStatus.AuthorizationRequired)) {
                val connected = GitHubConnection.connect(context, browserLauncher)
                if (run != githubRun) return
                status = when (connected) {
                    is GitHubResult.Success -> connected.value
                    is GitHubResult.Failure -> {
                        githubError = githubErrorMessage(connected.error)
                        return
                    }
                }
                githubStatus = status
                if (status.isSignedIn) requestNotificationPermission()
            }
            if (!status.isSignedIn) return
            // One-time offer to put projects kept on this phone on GitHub too. This one is never
            // among them: it has its remote already. For a Home it waits until that is in use here.
            if (!asHome && status is GitHubStatus.Connected) {
                mayOffer = true
            }
            when (val joined = GitHubConnection.joinRepository(context, owner, repo)) {
                is GitHubResult.Failure -> if (run == githubRun) githubError = githubErrorMessage(joined.error)
                is GitHubResult.Success -> {
                    if (run != githubRun) return
                    val login = GitHubConnection.signedInLogin(context)
                    if (joined.value.canFetch) {
                        pull(projectId)
                    } else if (login.equals(owner, ignoreCase = true)) {
                        // Their own repository: Holder just isn't allowed to use it.
                        githubError = "Holder isn't allowed to use $owner/$repo yet. Open GitHub and add it to the repositories Holder may use."
                        githubActionUrl = (status as? GitHubStatus.Connected)?.installationSettingsUrl
                    } else {
                        githubError = notJoinedText(login, joined.value)
                    }
                }
            }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            if (run == githubRun) githubError = error.message ?: "Couldn't reach GitHub"
        } finally {
            if (run == githubRun) githubBusy = false
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text(if (asHome) "Import My Data" else "Import Project") },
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
                if (asHome) USE_MY_HOME_HELP else "A recovery key allows you to open a project you created on another device, " +
                    "recover a project after losing or replacing a device, or open a project " +
                    "that someone has shared with you.",
                style = MaterialTheme.typography.bodySmall,
            )
            // A plain project's file holds no key, so it has no password.
            val plainFile = OpenedFile.isPlainProjectFile(token)
            val fromFile = !showKey && token.isNotBlank()
            // The text above says it all for the person's own Home.
            if (!asHome) Text(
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
                        // What comes next shows below, where the keyboard would cover it.
                        focusManager.clearFocus()
                        keyboard?.hide()
                        error = null
                        result = null
                        homeOutcome = null
                        githubOwnerRepo = null
                        githubStatus = null
                        githubError = null
                        scope.launch {
                            runCatching {
                                withContext(Dispatchers.IO) {
                                    HolderNative.importRecoveryTokenGlobal(if (plainFile) "" else pin, token)
                                }
                            }.fold(
                                onSuccess = { imported ->
                                    if (asHome && !imported.remoteHintPresent) {
                                        // Kept, it would only be in the way of the file that works.
                                        if (imported.projectCreated) runCatching {
                                            withContext(Dispatchers.IO) { HolderNative.deleteProject(imported.projectId) }
                                        }
                                        homeOutcome = Result.failure(HomeDoesNotSyncException())
                                    }
                                    result = imported
                                    pullStatus = imported.pullStatus
                                    pullError = imported.pullError
                                    // GitHub comes into it only once a pull was actually
                                    // attempted against a real remote and failed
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
                                            joinAndPull(imported.projectId, ownerRepo.first, ownerRepo.second, connect = false)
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
                val serverToCheck = !synced && pullError?.let(::syncErrorKind)?.isAboutServer == true
                val home = homeOutcome
                if (asHome && (synced || home != null)) {
                    HomeOutcome(home, onDone = onBack)
                } else Column(modifier = Modifier.padding(top = 16.dp)) {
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
                            githubOwnerRepo != null && r.projectCreated -> "Its cards are on GitHub. One more step, below, and they're here."
                            githubOwnerRepo != null -> "It syncs again once you're signed in. See below."
                            serverToCheck -> "Its cards aren't here yet, as this phone doesn't know its Git server. Open the project, then Project Sync, to check the server." +
                                if (asHome) " Then import this file again to make it your Home." else ""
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
                    if (synced || serverToCheck || (hasRemote != null && (hasRemote == false || !r.remoteHintPresent || !r.projectCreated))) {
                        Button(onClick = { onOpenProject(r.projectId) }, modifier = Modifier.padding(top = 12.dp)) {
                            Text(name?.let { "Open \"$it\"" } ?: "Open project")
                        }
                    }
                }

                val ownerRepo = githubOwnerRepo
                if (ownerRepo != null && pullStatus != "succeeded") {
                    val (owner, repo) = ownerRepo

                    // Coming back from GitHub with Holder's app now on their own account.
                    val coordinatorStatus by GitHubConnection.statusFlow.collectAsState()
                    LaunchedEffect(coordinatorStatus) {
                        if (githubStatus is GitHubStatus.InstallationRequired && coordinatorStatus is GitHubStatus.Connected) {
                            joinAndPull(r.projectId, owner, repo, connect = false)
                        }
                    }

                    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
                    JoinSection(
                        owner = owner,
                        status = githubStatus,
                        busy = githubBusy,
                        error = githubError,
                        actionUrl = githubActionUrl,
                        ownRepository = GitHubConnection.signedInLogin(context).equals(owner, ignoreCase = true),
                        onSignIn = { scope.launch { joinAndPull(r.projectId, owner, repo, connect = true) } },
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
                        onRetry = { scope.launch { joinAndPull(r.projectId, owner, repo, connect = false) } },
                    )
                }
            }
        }
    }
}

@Composable
private fun HomeOutcome(outcome: Result<Unit>?, onDone: () -> Unit) {
    if (outcome == null) {
        CircularProgressIndicator(modifier = Modifier.padding(top = 16.dp))
        return
    }
    val error = outcome.exceptionOrNull()
    Text(
        error?.let(::homeNotUsedText) ?: HOME_IS_HERE,
        color = if (error != null) MaterialTheme.colorScheme.error else Color.Unspecified,
        modifier = Modifier.padding(top = 16.dp),
    )
    Button(onClick = onDone, modifier = Modifier.padding(top = 12.dp)) { Text("Done") }
}

/** Gets someone from an imported project to its cards on GitHub: sign in, and the rest happens
 * by itself. [status] null means it hasn't been checked yet. [ownRepository] when the repository
 * is the signed-in account's own, which Holder's app must be allowed to use. */
@Composable
private fun JoinSection(
    owner: String,
    status: GitHubStatus?,
    busy: Boolean,
    error: String?,
    actionUrl: String?,
    ownRepository: Boolean,
    onSignIn: () -> Unit,
    onCancel: () -> Unit,
    onOpenUrl: (String) -> Unit,
    onFinishSetup: (String) -> Unit,
    onRetry: () -> Unit,
) {
    val signedOut = status is GitHubStatus.NotConnected || status is GitHubStatus.AuthorizationRequired
    Text(if (signedOut) "Sign in to get the cards" else "Getting the cards", style = MaterialTheme.typography.titleMedium)
    val explanation = when {
        status == null -> "Checking GitHub…"
        signedOut -> "This project is shared through $owner's GitHub. Sign in with the GitHub account $owner invited, and " +
            "Holder does the rest. If the project is yours, sign in as $owner."
        status is GitHubStatus.Unchecked -> "Your GitHub sign-in is saved, but Holder couldn't check it " +
            "(${githubCheckFailureReason(status.reason)}). Try again once you're online."
        busy -> "Joining the project…"
        else -> null
    }
    explanation?.let { Text(it, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp)) }
    error?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 4.dp)) }

    when {
        busy -> Row(modifier = Modifier.padding(top = 12.dp)) {
            CircularProgressIndicator()
            if (signedOut) TextButton(onClick = onCancel) { Text("Cancel sign-in") }
        }
        status == null -> {}
        signedOut -> Button(onClick = onSignIn, modifier = Modifier.padding(top = 8.dp)) { Text("Sign in to GitHub") }
        ownRepository && status is GitHubStatus.InstallationRequired -> {
            Button(onClick = { onFinishSetup(status.installUrl) }, modifier = Modifier.padding(top = 8.dp)) { Text("Open GitHub") }
            TextButton(onClick = onRetry) { Text("Try again") }
        }
        actionUrl != null -> {
            Button(onClick = { onOpenUrl(actionUrl) }, modifier = Modifier.padding(top = 8.dp)) { Text("Open GitHub") }
            TextButton(onClick = onRetry) { Text("Try again") }
        }
        else -> TextButton(onClick = onRetry) { Text("Try again") }
    }
}
