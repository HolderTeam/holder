package team.holder.android.ui.screens

import android.content.ClipData
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.ui.Alignment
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
import team.holder.android.HolderProject
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import kotlinx.coroutines.delay
import androidx.lifecycle.compose.LifecycleResumeEffect
import team.holder.android.HolderSettings
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.RepositoryAccess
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
fun GitSyncScreen(
    project: HolderProject,
    onBack: () -> Unit,
    onSetUpSync: () -> Unit,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
) {
    val currentRemoteUrl = project.gitRemoteUrl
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
    val githubStatus by GitHubConnection.statusFlow.collectAsState()
    val signedIn = githubStatus.isSignedIn
    val signedOut = githubStatus is GitHubStatus.NotConnected || githubStatus is GitHubStatus.AuthorizationRequired
    // Loaded here too: a notification can open this screen before any other has loaded it.
    LaunchedEffect(Unit) { runCatching { GitHubConnection.status(context) } }
    var repositoryAccess by remember(project.projectId) { mutableStateOf<RepositoryAccess?>(null) }
    LaunchedEffect(signedIn, githubOwnerRepo) { repositoryAccess = null }
    // Asked again on returning to the page and after each sync GitHub refused: the owner may
    // have removed or re-invited this account meanwhile. The last answer stays until the next.
    var accessCheck by remember(project.projectId) { mutableIntStateOf(0) }
    LaunchedEffect(signedIn, githubOwnerRepo, accessCheck) {
        val (owner, repo) = githubOwnerRepo ?: return@LaunchedEffect
        if (!signedIn) return@LaunchedEffect
        (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value?.let { repositoryAccess = it }
    }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)

    suspend fun refreshSyncStatus() {
        nowSeconds = System.currentTimeMillis() / 1000
        runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }
            .onSuccess {
                syncStatus = it
                if (it.lastSyncError?.let(::syncErrorKind)?.isRefusal == true) accessCheck++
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
        accessCheck++
        val job = scope.launch { refreshSyncStatus() }
        onPauseOrDispose { job.cancel() }
    }

    LaunchedEffect(project.projectId, currentRemoteUrl) {
        refreshSyncStatus()
    }

    /** Syncs. When GitHub refused last time, first accepts an invitation that may be waiting, so
     * being invited, or invited again, needs nothing more than this. */
    suspend fun syncNow(): Output {
        if (githubOwnerRepo != null && syncStatus?.lastSyncError?.let(::syncErrorKind)?.isRefusal == true &&
            GitHubConnection.statusFlow.value.isSignedIn
        ) {
            // Whatever it comes to, the sync says whether the project can be reached.
            GitHubConnection.joinRepository(context, githubOwnerRepo.first, githubOwnerRepo.second)
        }
        return syncNowOutput(HolderNative.gitSyncNow(project.projectId))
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

    // The server a check found, waiting for the person to say whether to trust it.
    var untrusted by remember(project.projectId) { mutableStateOf<UntrustedServer?>(null) }
    untrusted?.let { server ->
        TrustServerDialog(
            server,
            onTrust = {
                untrusted = null
                runAction("Sync", syncs = true) {
                    HolderNative.trustGitServer(server.key)
                    syncNow()
                }
            },
            onDismiss = { untrusted = null },
        )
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
                val lostAccess = signedIn && githubOwnerRepo != null &&
                    lostAccessToRepository(repositoryAccess, status)
                // Removed, nothing here can fix it: signing in again would change nothing.
                val lastErrorKind = status.lastSyncError?.let(::syncErrorKind).takeUnless { lostAccess }
                val line = if (lostAccess) {
                    SyncStatusLine("Holder can't reach ${githubOwnerRepo.first}'s repository any more.", needsYou = true)
                } else {
                    syncStatusLine(status, nowSeconds, backgroundSync, onGitHub = githubOwnerRepo != null)
                }
                Text(
                    line.text,
                    style = MaterialTheme.typography.bodyLarge,
                    color = if (line.needsYou) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface,
                )
                if (lostAccess) {
                    val owner = githubOwnerRepo.first
                    Text(
                        "$owner may have removed you from the project, or deleted its repository. The cards already on " +
                            "this phone stay here, but they won't sync. If you think this is a mistake, ask $owner.",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.padding(top = 4.dp),
                    )
                    Text(
                        "If $owner has invited you again, tap Sync now.",
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 8.dp),
                    )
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

                    if (lastErrorKind?.isAboutServer == true) {
                        Button(
                            enabled = !isBusy,
                            modifier = Modifier.padding(top = 8.dp),
                            onClick = {
                                runAction("Check", syncs = true) {
                                    val result = HolderNative.testGitRemote(project.projectId)
                                    untrusted = untrustedServer(result)
                                    // Trusted since, or no longer the problem: a sync says what is.
                                    if (untrusted == null) syncNow() else Output.needsYou(statusText(result.status), result.errorMessage)
                                }
                            },
                        ) { Text(if (busyLabel == "Check") "Checking…" else "Check the server") }
                    }

                    // GitHub refused: a sign-in is all it takes, unless this account isn't let in.
                    if (githubOwnerRepo != null && lastErrorKind?.isRefusal == true) {
                        if (signedOut) {
                            Text(
                                "Sign in to GitHub as ${githubOwnerRepo.first}, or as someone they invited, and Holder does the rest.",
                                style = MaterialTheme.typography.bodyMedium,
                                modifier = Modifier.padding(top = 8.dp),
                            )
                            Button(
                                enabled = !isBusy,
                                modifier = Modifier.padding(top = 8.dp),
                                onClick = {
                                    runAction("Sign in", syncs = true) {
                                        when (val connected = withContext(Dispatchers.Main) { GitHubConnection.connect(context, browserLauncher) }) {
                                            is GitHubResult.Failure -> Output.needsYou("Couldn't sign in: ${githubErrorMessage(connected.error)}")
                                            is GitHubResult.Success ->
                                                if (connected.value.isSignedIn) syncNow()
                                                else Output.needsYou("GitHub didn't sign you in. Try again.")
                                        }
                                    }
                                },
                            ) { Text(if (busyLabel == "Sign in") "Signing in…" else "Sign in to GitHub") }
                            if (busyLabel == "Sign in") {
                                TextButton(onClick = { scope.launch { GitHubConnection.cancelConnect() } }) { Text("Cancel sign-in") }
                            }
                        } else if (signedIn) {
                            Text(
                                refusedText(githubOwnerRepo.first, repositoryAccess),
                                style = MaterialTheme.typography.bodyMedium,
                                modifier = Modifier.padding(top = 8.dp),
                            )
                            val settings = (githubStatus as? GitHubStatus.Connected)
                                ?.takeIf { repositoryAccess?.canPush == true || it.login.equals(githubOwnerRepo.first, ignoreCase = true) }
                            settings?.let { TextButton(onClick = { openUrlExternally(context, it.installationSettingsUrl) }) { Text("Manage repository access") } }
                        }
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
                                    syncNow()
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
                    if (needsKeyOnServer(currentRemoteUrl, syncStatus?.lastSyncError?.let(::syncErrorKind))) {
                        DeviceKeySection(project, currentRemoteUrl, output)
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
