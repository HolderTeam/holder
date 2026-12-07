package team.holder.android.ui.screens

import android.content.ClipData
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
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
    ProjectPage(projectId, "Project settings", onBack) { project, output ->
        val scope = rememberCoroutineScope()
        var name by remember(project) { mutableStateOf(project.name) }
        var renaming by remember { mutableStateOf(false) }
        var confirmingDeletion by remember { mutableStateOf(false) }
        var busy by remember { mutableStateOf(false) }
        val encrypted = project.privacyMode == "encrypted_git"

        Text("Project name", style = MaterialTheme.typography.titleMedium)
        Text(name, modifier = Modifier.padding(top = 4.dp))
        TextButton(onClick = { renaming = true }, enabled = !busy) { Text("Rename project") }

        HorizontalDivider(modifier = Modifier.padding(vertical = 12.dp))
        Text("Connection", style = MaterialTheme.typography.titleMedium)
        TextButton(onClick = onRemoteSettings, enabled = !busy) { Text("Remote repository") }

        HorizontalDivider(modifier = Modifier.padding(vertical = 12.dp))
        Text("Encryption and recovery", style = MaterialTheme.typography.titleMedium)
        Text(
            if (encrypted) "This project’s cards are encrypted." else "This project’s cards are stored as plain text.",
            modifier = Modifier.padding(top = 4.dp),
        )
        if (encrypted) {
            TextButton(onClick = onRecoveryKey, enabled = !busy) { Text("Export recovery key") }
        }

        HorizontalDivider(modifier = Modifier.padding(vertical = 12.dp))
        TextButton(onClick = { confirmingDeletion = true }, enabled = !busy) {
            Text("Delete project", color = MaterialTheme.colorScheme.error)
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

@Composable
fun RemoteRepositoryScreen(projectId: String, onBack: () -> Unit) {
    ProjectPage(projectId, "Remote repository", onBack) { project, output ->
        var savedRemote by remember(project) { mutableStateOf(project.gitRemoteUrl.orEmpty()) }
        var draft by rememberSaveable(projectId) { mutableStateOf(project.gitRemoteUrl.orEmpty()) }
        var busy by remember { mutableStateOf(false) }
        var confirmingRemoval by remember { mutableStateOf(false) }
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

        val candidate = draft.trim()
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
                    if (blocked == null) Output.done("Remote saved.") else Output.needsYou("Remote saved.", blocked)
                }
            },
            modifier = Modifier.padding(top = 8.dp),
        ) { Text("Save remote") }
        TextButton(
            enabled = !busy && candidate.isNotBlank(),
            onClick = {
                runAction("Test") {
                    val blocked = localNetwork.ensureAllowed(LocalNetworkAccess.hostOfGitRemote(candidate))
                    if (blocked != null) {
                        Output.needsYou(blocked)
                    } else {
                        val result = withContext(Dispatchers.IO) { HolderNative.probeRemoteUrl(projectId, candidate) }
                        val text = statusText(result.status)
                        result.errorMessage?.let { Output.needsYou(text, it) } ?: Output.done(text)
                    }
                }
            },
        ) { Text("Test connection") }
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
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun ProjectPage(
    projectId: String,
    title: String,
    onBack: () -> Unit,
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
                .padding(16.dp),
        ) {
            val project = loaded?.getOrNull()
            if (project == null) {
                Text(if (loaded == null) "Loading project…" else "Couldn't open this project.")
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
