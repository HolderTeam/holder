package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.git.backup.BackupRestore
import team.holder.android.git.backup.RestoreOutcome
import team.holder.android.git.backup.RestoreResult
import team.holder.android.git.backup.SnapshotContents
import team.holder.android.git.backup.SnapshotGroup
import team.holder.android.git.backup.SnapshotProtection
import team.holder.android.git.backup.SnapshotReader
import team.holder.android.git.backup.snapshotFile
import team.holder.android.ui.LoadState

/**
 * The screen behind both of BACKUP_RESTORE_IMPLEMENTATION_PLAN.md step 9's entry points --
 * the automatic post-reinstall offer (see [team.holder.android.git.backup.RestoreOffer]) and
 * the manual "Restore from backup" button in Settings -- reached identically either way, with
 * no argument distinguishing them: this screen always just reads whatever snapshot file is
 * actually on disk right now (see [team.holder.android.git.backup.snapshotFile]).
 *
 * What comes back has the IDs it had, so once this phone has the person's real Home, both are
 * combined there, and a project that Home lists becomes the real one. So this doesn't offer to
 * create repositories for them: whoever has synced before would get a second copy of each.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun RestoreBackupScreen(onBack: () -> Unit, onUseMyHome: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()

    var groupsState by remember { mutableStateOf<LoadState<SnapshotContents>>(LoadState.Loading) }
    var running by remember { mutableStateOf(false) }
    var progress by remember { mutableStateOf<Pair<Int, SnapshotGroup>?>(null) }
    var results by remember { mutableStateOf<List<RestoreResult>?>(null) }
    // Whether this phone's Home doesn't sync, so the person's other devices may have a newer one.
    var homeIsLocal by remember { mutableStateOf(false) }

    LaunchedEffect(Unit) {
        groupsState = runCatching {
            withContext(Dispatchers.IO) { SnapshotReader.read(snapshotFile(context)) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
        // This is the exact moment SnapshotProtection's guard (see its doc comment) exists to
        // protect: a human has now actually seen whatever was at snapshotFile, on every path
        // through this screen -- automatic offer or manual entry, successful read or not -- so
        // it's safe to let SnapshotWorker's automatic regeneration resume. A no-op if never
        // armed (the overwhelmingly common case: no pending inbound snapshot at all).
        SnapshotProtection.disarm(context.filesDir)
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Restore from backup") },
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
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
        ) {
            when (val state = groupsState) {
                is LoadState.Loading -> CircularProgressIndicator()
                is LoadState.Error -> Text(
                    "Couldn't read the backup snapshot: ${state.message}",
                    color = MaterialTheme.colorScheme.error,
                )
                is LoadState.Success -> RestoreContent(
                    groups = state.value.groups,
                    unreadableCards = state.value.unreadableCards,
                    running = running,
                    progress = progress,
                    results = results,
                    homeIsLocal = homeIsLocal,
                    onRestore = {
                        running = true
                        scope.launch {
                            val settled = BackupRestore.restoreAll(state.value.groups) { index, _, group ->
                                progress = index to group
                            }
                            homeIsLocal = runCatching {
                                withContext(Dispatchers.IO) { HolderNative.listProjects() }
                            }.getOrDefault(emptyList()).any { it.isHome && it.gitRemoteUrl.isNullOrBlank() }
                            results = settled
                            running = false
                        }
                    },
                    onDone = onBack,
                    onUseMyHome = onUseMyHome,
                )
            }
        }
    }
}

@Composable
private fun RestoreContent(
    groups: List<SnapshotGroup>,
    unreadableCards: Int,
    running: Boolean,
    progress: Pair<Int, SnapshotGroup>?,
    results: List<RestoreResult>?,
    homeIsLocal: Boolean,
    onRestore: () -> Unit,
    onDone: () -> Unit,
    onUseMyHome: () -> Unit,
) {
    if (groups.isEmpty()) {
        Text(
            if (unreadableCards > 0) {
                "This backup was made by a different version of Holder and can't be read here."
            } else {
                "No backup snapshot found on this device."
            },
        )
        return
    }

    val settledResults = results
    when {
        settledResults != null -> {
            settledResults.forEach { result ->
                when (val outcome = result.outcome) {
                    is RestoreOutcome.Success ->
                        Text(
                            when (outcome.addedCards) {
                                0 -> "${outcome.project.name}: everything was already here."
                                1 -> "${outcome.project.name}: 1 card is back."
                                else -> "${outcome.project.name}: ${outcome.addedCards} cards are back."
                            } + when (outcome.cardsInTrash) {
                                0 -> ""
                                1 -> " 1 card is in the Trash."
                                else -> " ${outcome.cardsInTrash} cards are in the Trash."
                            },
                            modifier = Modifier.padding(top = 4.dp),
                        )
                    is RestoreOutcome.Failure ->
                        Text(
                            "${result.group.projectName}: couldn't restore: ${outcome.message}",
                            color = MaterialTheme.colorScheme.error,
                        )
                }
            }
            if (homeIsLocal && settledResults.any { it.outcome is RestoreOutcome.Success }) {
                Text(
                    "Do you use Holder on your computer too? Set up syncing, and what's new there " +
                        "is added to these cards.",
                    modifier = Modifier.padding(top = 12.dp),
                )
                Button(onClick = onUseMyHome, modifier = Modifier.padding(top = 16.dp)) { Text("Set Up Syncing") }
                TextButton(onClick = onDone) { Text("Done") }
            } else {
                Button(onClick = onDone, modifier = Modifier.padding(top = 16.dp)) { Text("Done") }
            }
        }
        running -> {
            val (index, group) = progress ?: (0 to null)
            Row(verticalAlignment = Alignment.CenterVertically) {
                CircularProgressIndicator(modifier = Modifier.size(20.dp))
                Text(
                    "Restoring ${index + 1} of ${groups.size}" + (group?.let { ": ${it.projectName}" } ?: ""),
                    modifier = Modifier.padding(start = 8.dp),
                )
            }
        }
        else -> {
            Text("Found a backup on this device with ${groups.size} " + (if (groups.size == 1) "project" else "projects") + ":")
            groups.forEach { group ->
                Text(
                    "• ${group.projectName}: ${group.cardCount} " + (if (group.cardCount == 1) "card" else "cards"),
                    modifier = Modifier.padding(top = 4.dp),
                )
            }
            if (unreadableCards > 0) {
                Text(
                    "$unreadableCards " + (if (unreadableCards == 1) "card" else "cards") +
                        " in this backup came from a different version of Holder and can't be restored here.",
                    modifier = Modifier.padding(top = 4.dp),
                )
            }
            Text(
                "Your cards come back as they were when the backup was made. Nothing that is on this " +
                    "phone is replaced.",
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 12.dp),
            )
            Button(onClick = onRestore, modifier = Modifier.padding(top = 16.dp)) { Text("Restore") }
        }
    }
}
