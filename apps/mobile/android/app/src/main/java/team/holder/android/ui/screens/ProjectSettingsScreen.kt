package team.holder.android.ui.screens

import android.content.ClipData
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.calculateStartPadding
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.ListItem
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.LayoutDirection
import team.holder.android.GitSyncStatus
import team.holder.android.R
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.parseGitHubOwnerRepo
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.ClipEntry
import androidx.compose.ui.platform.LocalClipboard
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.network.LocalNetworkAccess
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.Output
import team.holder.android.ui.OutputKind
import team.holder.android.ui.OutputLog
import team.holder.android.ui.OutputPane
import team.holder.android.ui.TextInputDialog
import team.holder.android.ui.rememberLocalNetworkPermission

@Composable
fun ProjectSettingsScreen(
    projectId: String,
    onBack: () -> Unit,
    onRemoteSettings: () -> Unit,
    onRecoveryKey: () -> Unit,
) {
    ProjectPage(projectId, "Project settings", onBack, contentPadding = PaddingValues(vertical = 8.dp)) { project, output ->
        val scope = rememberCoroutineScope()
        var name by remember(project) { mutableStateOf(project.name) }
        var renaming by remember { mutableStateOf(false) }
        var confirmingDeletion by remember { mutableStateOf(false) }
        var busy by remember { mutableStateOf(false) }
        val encrypted = project.privacyMode == "encrypted_git"

        // Rows, as Android's own settings are: what each is, what it's set to now.
        // Home holds what opens the other projects: Core refuses to rename or delete it.
        SettingsRow("Name", name, enabled = !busy, onClick = if (project.isHome) null else ({ renaming = true }))
        SettingsRow("Remote repository", remoteSummary(project.gitRemoteUrl), enabled = !busy, opensPage = true, onClick = onRemoteSettings)
        if (encrypted) {
            CardTitlesInGitHistoryRow(projectId, enabled = !busy, output)
            SettingsRow("Export recovery key", "This project’s cards are encrypted. The key unlocks them on another device.", enabled = !busy, opensPage = true, onClick = onRecoveryKey)
        } else {
            SettingsRow("Encryption", "None. This project’s cards are stored as plain text.")
        }
        if (!project.isHome) {
            HorizontalDivider(modifier = Modifier.padding(vertical = 8.dp))
            SettingsRow("Delete project", "Removes it and its cards from this device.", enabled = !busy, danger = true) { confirmingDeletion = true }
        }

        if (renaming) {
            TextInputDialog(
                title = "Rename project",
                label = "Name",
                initialValue = name,
                confirmLabel = "Rename",
                onConfirm = { updatedName ->
                    if (!busy) {
                        busy = true
                        renaming = false
                        scope.launch {
                            try {
                                name = withContext(Dispatchers.IO) {
                                    HolderNative.renameProject(projectId, updatedName)
                                }.name
                                output.add("Rename", Output.done("Renamed to $name."))
                            } catch (cancelled: CancellationException) {
                                throw cancelled
                            } catch (failure: Exception) {
                                output.add("Rename", Output.needsYou("Couldn't rename this project.", failure.message))
                            } finally {
                                busy = false
                            }
                        }
                    }
                },
                onDismiss = { renaming = false },
            )
        }

        if (confirmingDeletion) {
            AlertDialog(
                onDismissRequest = { confirmingDeletion = false },
                title = { Text("Delete \"$name\"?") },
                text = { Text("This removes the project and its cards from Holder on this device.") },
                confirmButton = {
                    TextButton(onClick = {
                        if (!busy) {
                            busy = true
                            confirmingDeletion = false
                            scope.launch {
                                try {
                                    withContext(Dispatchers.IO) { HolderNative.deleteProject(projectId) }
                                    onBack()
                                } catch (cancelled: CancellationException) {
                                    throw cancelled
                                } catch (failure: Exception) {
                                    output.add("Delete", Output.needsYou("Couldn't delete this project.", failure.message))
                                } finally {
                                    busy = false
                                }
                            }
                        }
                    }) { Text("Delete", color = MaterialTheme.colorScheme.error) }
                },
                dismissButton = {
                    TextButton(onClick = { confirmingDeletion = false }) { Text("Cancel") }
                },
            )
        }
    }
}

internal const val CARD_TITLES_IN_GIT_HISTORY = "Include card titles in Git history"

internal const val CARD_TITLES_IN_GIT_HISTORY_HELP =
    "Makes Git history more readable outside Holder. The Git server can read the titles, and the names of files, " +
        "even though this project is encrypted. For changes from now on, on all its devices."

/** Off unless the project's people turned it on. Not shown until the project has had its first sync, which brings the
 * choice with it. */
@Composable
private fun CardTitlesInGitHistoryRow(projectId: String, enabled: Boolean, output: OutputLog) {
    val scope = rememberCoroutineScope()
    var included by remember(projectId) { mutableStateOf<Boolean?>(null) }
    var saving by remember { mutableStateOf(false) }
    LifecycleResumeEffect(projectId) {
        val loading = scope.launch {
            try {
                included = withContext(Dispatchers.IO) { HolderNative.cardTitlesInGitHistory(projectId) }
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                included = null
            }
        }
        onPauseOrDispose { loading.cancel() }
    }
    val current = included ?: return
    ListItem(
        headlineContent = { Text(CARD_TITLES_IN_GIT_HISTORY) },
        supportingContent = { Text(CARD_TITLES_IN_GIT_HISTORY_HELP) },
        trailingContent = { Switch(checked = current, onCheckedChange = null) },
        modifier = Modifier.toggleable(value = current, enabled = enabled && !saving, role = Role.Switch) { wanted ->
            saving = true
            scope.launch {
                try {
                    included = withContext(Dispatchers.IO) { HolderNative.setCardTitlesInGitHistory(projectId, wanted) }
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (failure: Exception) {
                    output.add("Card titles", Output.needsYou("Couldn't change this setting.", failure.message))
                } finally {
                    saving = false
                }
            }
        },
    )
}

/** One settings row: [title] above its [value]. A row that [opensPage] shows an arrow. */
@Composable
private fun SettingsRow(
    title: String,
    value: String,
    enabled: Boolean = true,
    opensPage: Boolean = false,
    danger: Boolean = false,
    onClick: (() -> Unit)? = null,
) {
    ListItem(
        headlineContent = { Text(title, color = if (danger) MaterialTheme.colorScheme.error else Color.Unspecified) },
        supportingContent = { Text(value) },
        trailingContent = if (opensPage) {
            { Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null) }
        } else {
            null
        },
        modifier = if (onClick != null) Modifier.clickable(enabled = enabled, onClick = onClick) else Modifier,
    )
}

/** Where a project syncs, as its settings row says it. */
internal fun remoteSummary(remoteUrl: String?): String {
    if (remoteUrl.isNullOrBlank()) return "None. This project is stored on this device only."
    return parseGitHubOwnerRepo(remoteUrl)?.let { (owner, repo) -> "$owner/$repo on GitHub" } ?: remoteUrl
}

@Composable
fun RemoteRepositoryScreen(projectId: String, onBack: () -> Unit) {
    ProjectPage(projectId, "Remote repository", onBack) { project, output ->
        var savedRemote by remember(project) { mutableStateOf(project.gitRemoteUrl.orEmpty()) }
        var draft by rememberSaveable(projectId) { mutableStateOf(project.gitRemoteUrl.orEmpty()) }
        var busy by remember { mutableStateOf(false) }
        var confirmingRemoval by remember { mutableStateOf(false) }
        // The address last tested and found reachable, shown beside the button while it's typed.
        var reachable by remember { mutableStateOf<String?>(null) }
        // The server a test found, waiting for the person to say whether to trust it.
        var untrusted by remember { mutableStateOf<UntrustedServer?>(null) }
        val scope = rememberCoroutineScope()
        val localNetwork = rememberLocalNetworkPermission()
        LocalNetworkPermissionDialog(localNetwork)

        fun runAction(label: String, action: suspend () -> Output) {
            if (busy) return
            busy = true
            output.add(label, OutputKind.Progress, "Working…")
            scope.launch {
                try {
                    output.add(label, action())
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    output.add(label, Output.needsYou("Failed.", error.message ?: error::class.java.simpleName))
                } finally {
                    busy = false
                }
            }
        }

        suspend fun test(address: String): Output {
            val blocked = localNetwork.ensureAllowed(LocalNetworkAccess.hostOfGitRemote(address))
            if (blocked != null) return Output.needsYou(blocked)
            val result = withContext(Dispatchers.IO) { HolderNative.probeRemoteUrl(projectId, address) }
            val text = statusText(result.status)
            reachable = if (result.errorMessage == null) address else null
            untrusted = untrustedServer(result)
            return result.errorMessage?.let { Output.needsYou(text, it) } ?: Output.done(text)
        }

        val candidate = draft.trim()
        untrusted?.let { server ->
            TrustServerDialog(
                server,
                onTrust = {
                    untrusted = null
                    runAction("Test") {
                        withContext(Dispatchers.IO) { HolderNative.trustGitServer(server.key) }
                        test(candidate)
                    }
                },
                onDismiss = { untrusted = null },
            )
        }
        Text(
            if (savedRemote.isBlank()) {
                "This project is stored on this device. Enter the address of a Git repository to set up sync."
            } else {
                "This address is where Holder pulls and pushes this project."
            },
        )
        OutlinedTextField(
            value = draft,
            onValueChange = {
                draft = it
            },
            label = { Text("Remote URL") },
            placeholder = { Text("ssh://git@host/path/repo.git") },
            // Or the keyboard corrects parts of the address as words.
            keyboardOptions = KeyboardOptions(
                capitalization = KeyboardCapitalization.None,
                autoCorrectEnabled = false,
                keyboardType = KeyboardType.Uri,
            ),
            enabled = !busy,
            singleLine = true,
            modifier = Modifier.fillMaxWidth().padding(top = 12.dp),
        )
        Button(
            enabled = !busy && candidate.isNotBlank() && candidate != savedRemote,
            onClick = {
                runAction("Save") {
                    val blocked = localNetwork.ensureAllowed(LocalNetworkAccess.hostOfGitRemote(candidate))
                    val updated = withContext(Dispatchers.IO) {
                        HolderNative.updateProjectGitRemote(projectId, candidate)
                    }
                    savedRemote = updated.gitRemoteUrl.orEmpty()
                    draft = savedRemote
                    if (blocked != null) {
                        Output.needsYou("Remote saved.", blocked)
                    } else {
                        // A server new to this phone is asked about now, not after a sync has failed.
                        output.add("Save", OutputKind.Progress, "Remote saved. Checking it…")
                        val tested = test(savedRemote)
                        if (tested.kind == OutputKind.Done) Output.done("Remote saved. It's reachable.")
                        else tested.copy(text = "Remote saved, but not reached yet. ${tested.text}")
                    }
                }
            },
            modifier = Modifier.padding(top = 8.dp),
        ) { Text("Save remote") }
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(
                enabled = !busy && candidate.isNotBlank(),
                onClick = {
                    runAction("Test") { test(candidate) }
                },
            ) { Text("Test connection") }
            if (reachable != null && reachable == candidate) {
                Text("Reachable", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
        if (savedRemote.isNotBlank()) {
            TextButton(onClick = { confirmingRemoval = true }, enabled = !busy) { Text("Remove remote") }
        }
        if (confirmingRemoval) {
            AlertDialog(
                onDismissRequest = { confirmingRemoval = false },
                title = { Text("Remove remote?") },
                text = { Text("The project will stay on this device. Holder will stop syncing it with this repository.") },
                confirmButton = {
                    TextButton(onClick = {
                        confirmingRemoval = false
                        runAction("Remove") {
                            withContext(Dispatchers.IO) { HolderNative.updateProjectGitRemote(projectId, null) }
                            savedRemote = ""
                            draft = ""
                            Output.done("Remote removed.")
                        }
                    }) { Text("Remove") }
                },
                dismissButton = { TextButton(onClick = { confirmingRemoval = false }) { Text("Cancel") } },
            )
        }
        // Which key it is depends on the address.
        if (savedRemote.isNotBlank()) DeviceKeySection(project, savedRemote, output)
    }
}

/** Whether the key shows before it's asked for: only when the person may need to add
 * it somewhere themselves. A GitHub remote syncs with the
 * GitHub sign-in, and never does; nor does another remote that has already synced. */
internal fun defaultShowDeviceKey(remoteUrl: String, syncStatus: GitSyncStatus?): Boolean {
    if (parseGitHubOwnerRepo(remoteUrl) != null) return false
    val everSyncedOk = syncStatus?.let { it.lastSyncError == null && (it.lastPushAt != null || it.lastPullAt != null) } ?: false
    return !everSyncedOk
}

/** The SSH key the project signs in with at [remote], for someone setting up Git by hand. On their own
 * server it's the phone's, until they ask for one for this project alone. */
@Composable
internal fun DeviceKeySection(project: HolderProject, remote: String, output: OutputLog) {
    val scope = rememberCoroutineScope()
    val onGitHub = parseGitHubOwnerRepo(remote) != null
    var own by remember(project.projectId, remote) { mutableStateOf(onGitHub) }
    var keyLine by remember(project.projectId, remote) { mutableStateOf("") }
    var shownByDefault by remember(project.projectId, remote) { mutableStateOf(false) }
    // The person's own choice, once made, wins over the default.
    var shown by rememberSaveable(project.projectId, remote) { mutableStateOf<Boolean?>(null) }
    var confirmingOwn by remember { mutableStateOf(false) }
    val visible = shown ?: shownByDefault
    LaunchedEffect(project.projectId, remote) {
        own = onGitHub || withContext(Dispatchers.IO) { runCatching { GitIdentity.hasOwnKey(project.projectId) }.getOrDefault(false) }
        val status = runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }.getOrNull()
        shownByDefault = defaultShowDeviceKey(remote, status)
    }
    // Only once it's shown, as that makes the key.
    LaunchedEffect(project.projectId, remote, visible, own) {
        if (!visible) return@LaunchedEffect
        try {
            keyLine = withContext(Dispatchers.IO) {
                if (own) GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(project.projectId)) else GitIdentity.sshPublicKeyLine()
            }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            output.add("Key", Output.needsYou("Couldn't read this phone's key.", error.message))
        }
    }
    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
    Text(if (own) "This project’s key" else "This phone’s key", style = MaterialTheme.typography.titleMedium)
    Text(
        when {
            onGitHub -> "Not needed when you're signed in to GitHub. Setting up Git yourself? Add it to the repository as a deploy key that can write."
            own -> "Only this project uses it. Add it to the repository on your server, and let it write."
            else -> "Your projects on servers of your own all use it. Add it to your account there, once for each server."
        },
        style = MaterialTheme.typography.bodySmall,
        modifier = Modifier.padding(top = 4.dp),
    )
    TextButton(onClick = { shown = !visible }) { Text(if (visible) "Hide key" else "Show key") }
    if (visible && keyLine.isNotBlank()) PublicKey(keyLine)
    if (visible && !own) TextButton(onClick = { confirmingOwn = true }) { Text("Use a key for only this project") }
    if (confirmingOwn) {
        AlertDialog(
            onDismissRequest = { confirmingOwn = false },
            title = { Text("Use a key for only this project?") },
            text = { Text("This project won't sync until you've added its new key to the repository on your server. It can't go back to the phone's key.") },
            confirmButton = {
                TextButton(onClick = {
                    confirmingOwn = false
                    scope.launch {
                        runCatching { withContext(Dispatchers.IO) { GitIdentity.ensureKeyPair(GitIdentity.aliasForProject(project.projectId)) } }
                            .onSuccess { own = true }
                            .onFailure { output.add("Key", Output.needsYou("Couldn't make a key.", it.message)) }
                    }
                }) { Text("Make Key") }
            },
            dismissButton = { TextButton(onClick = { confirmingOwn = false }) { Text("Cancel") } },
        )
    }
}

/** A public key, and a button to copy it. */
@Composable
internal fun PublicKey(line: String) {
    val scope = rememberCoroutineScope()
    val clipboard = LocalClipboard.current
    Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(line, style = MaterialTheme.typography.bodySmall, modifier = Modifier.weight(1f))
        IconButton(onClick = {
            scope.launch { clipboard.setClipEntry(ClipEntry(ClipData.newPlainText("Public key", line))) }
        }) {
            Icon(painterResource(R.drawable.ic_copy), contentDescription = "Copy public key")
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun ProjectPage(
    projectId: String,
    title: String,
    onBack: () -> Unit,
    contentPadding: PaddingValues = PaddingValues(16.dp),
    content: @Composable (HolderProject, OutputLog) -> Unit,
) {
    val loaded = rememberProjectLoad(projectId)
    // What the page's actions report goes here, so its controls stay put.
    val output = remember(projectId) { OutputLog() }
    val clipboard = LocalClipboard.current
    val scope = rememberCoroutineScope()
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text(title) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
        bottomBar = {
            OutputPane(output, onCopy = { text ->
                scope.launch { clipboard.setClipEntry(ClipEntry(ClipData.newPlainText("Output", text))) }
            })
        },
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(innerPadding)
                .consumeWindowInsets(innerPadding)
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(contentPadding),
        ) {
            val project = loaded?.getOrNull()
            if (project == null) {
                Text(
                    if (loaded == null) "Loading project…" else "Couldn't open this project.",
                    modifier = Modifier.padding(horizontal = 16.dp - contentPadding.calculateStartPadding(LayoutDirection.Ltr)),
                )
            } else {
                content(project, output)
            }
        }
    }
}

/** Reloads project metadata when returning from another project screen that may have edited it. */
@Composable
internal fun rememberProjectLoad(projectId: String): Result<HolderProject>? {
    var loaded by remember(projectId) { mutableStateOf<Result<HolderProject>?>(null) }
    val scope = rememberCoroutineScope()
    LifecycleResumeEffect(projectId) {
        val job = scope.launch {
            try {
                loaded = Result.success(withContext(Dispatchers.IO) { HolderNative.getProject(projectId) })
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                loaded = Result.failure(error)
            }
        }
        onPauseOrDispose { job.cancel() }
    }
    return loaded
}
