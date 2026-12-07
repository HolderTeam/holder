package team.holder.android.ui.screens

import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch
import team.holder.android.HolderSettings
import team.holder.android.git.github.Contributor
import team.holder.android.git.github.ContributorRemoval
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.RepositoryKey
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.git.github.leftoverMessage
import team.holder.android.git.github.removalMessage
import team.holder.android.ui.Output
import team.holder.android.ui.githubErrorMessage

/** Who can work on a GitHub project, for its owner to remove someone or cancel an invitation. */
@Composable
fun ContributorsScreen(projectId: String, onBack: () -> Unit) {
    ProjectPage(projectId, "Contributors", onBack, contentPadding = PaddingValues(vertical = 8.dp)) { project, output ->
        val context = LocalContext.current
        val scope = rememberCoroutineScope()
        val repository = project.gitRemoteUrl?.let(::parseGitHubOwnerRepo)
        val showDetails by HolderSettings.showSyncDetails(context).collectAsState(initial = false)
        var contributors by remember(projectId) { mutableStateOf<GitHubResult<List<Contributor>>?>(null) }
        // Keys Holder added for people who are no longer contributors: their devices can still sync.
        var leftover by remember(projectId) { mutableStateOf<GitHubResult<List<RepositoryKey>>?>(null) }
        var confirmingKey by remember { mutableStateOf<RepositoryKey?>(null) }
        var removingKey by remember { mutableStateOf<Long?>(null) }
        var reload by remember(projectId) { mutableIntStateOf(0) }
        var repositoryAccess by remember(projectId) { mutableStateOf<GitHubResult<RepositoryAccess>?>(null) }
        var accessReload by remember(projectId) { mutableIntStateOf(0) }
        var confirming by remember { mutableStateOf<Contributor?>(null) }
        // Whoever is being removed, so their row says so while the others wait.
        var removing by remember { mutableStateOf<String?>(null) }
        val inset = Modifier.padding(horizontal = 16.dp)

        if (repository == null) {
            Text("This project isn't on GitHub, so its contributors are managed where it's hosted.", modifier = inset)
            return@ProjectPage
        }
        val (owner, repo) = repository
        LaunchedEffect(accessReload, owner, repo) {
            repositoryAccess = try {
                GitHubConnection.repositoryAccess(context, owner, repo)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
            }
        }
        LaunchedEffect(reload, owner, repo) {
            val loaded = try {
                GitHubConnection.contributors(context, owner, repo)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
            }
            contributors = loaded
            leftover = when (loaded) {
                is GitHubResult.Failure -> null
                is GitHubResult.Success -> try {
                    ContributorRemoval.devicesStillSyncing(context, owner, repo, loaded.value)
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
                }
            }
        }

        when (val loaded = contributors) {
            null -> Text("Checking…", modifier = inset)
            is GitHubResult.Failure -> {
                Text("Couldn't get the contributors from GitHub: ${githubErrorMessage(loaded.error)}", modifier = inset)
                TextButton(onClick = { contributors = null; reload++ }, modifier = inset) { Text("Try again") }
            }
            is GitHubResult.Success -> {
                if (loaded.value.none { it !is Contributor.Member || !it.owner }) {
                    Text("Only you so far. Invite someone from Share project.", modifier = inset.padding(bottom = 8.dp))
                }
                loaded.value.forEach { contributor ->
                    ListItem(
                        headlineContent = { Text(contributor.login) },
                        supportingContent = { Text(contributorRole(contributor)) },
                        trailingContent = if (contributor is Contributor.Member && contributor.owner) {
                            null
                        } else {
                            {
                                TextButton(enabled = removing == null, onClick = { confirming = contributor }) {
                                    Text(
                                        when {
                                            removing == contributor.login -> "Removing…"
                                            contributor is Contributor.Invited -> "Cancel"
                                            else -> "Remove"
                                        },
                                    )
                                }
                            }
                        },
                    )
                }
            }
        }

        // Other devices: only the repository's admin can add or remove them. Shown whether or not
        // the people above loaded, so a request opened from a notification can always be handled.
        when (val access = repositoryAccess) {
            null -> Unit
            is GitHubResult.Failure -> {
                Text(
                    "Couldn't check your access to this repository on GitHub: ${githubErrorMessage(access.error)}",
                    modifier = inset.padding(top = 16.dp),
                )
                TextButton(onClick = { repositoryAccess = null; accessReload++ }, modifier = inset) { Text("Try again") }
            }
            is GitHubResult.Success -> if (access.value == RepositoryAccess.Admin) {
                DeviceRequestsSection(project, owner, repo, output, refresh = reload, modifier = inset)
                when (val keys = leftover) {
                    null, is GitHubResult.Success -> Unit
                    is GitHubResult.Failure -> Text(
                        "Couldn't check whether former contributors' devices can still sync: ${githubErrorMessage(keys.error)}",
                        modifier = inset.padding(top = 8.dp),
                    )
                }
                val stillSyncing = (leftover as? GitHubResult.Success)?.value.orEmpty()
                if (stillSyncing.isNotEmpty()) {
                    Text(
                        "Devices that can still sync",
                        style = MaterialTheme.typography.titleSmall,
                        modifier = inset.padding(top = 16.dp),
                    )
                    stillSyncing.forEach { key ->
                        ListItem(
                            headlineContent = { Text(key.deviceName ?: "A device") },
                            supportingContent = { Text("${key.login ?: "Someone"} · no longer a contributor") },
                            trailingContent = {
                                TextButton(enabled = removingKey == null && removing == null, onClick = { confirmingKey = key }) {
                                    Text(if (removingKey == key.id) "Removing…" else "Remove")
                                }
                            },
                        )
                    }
                }
                DevicesGivenAccessSection(project, owner, repo, output, showDetails, refresh = reload, modifier = inset)
            }
        }

        confirmingKey?.let { key ->
            val name = key.deviceName ?: "this device"
            AlertDialog(
                onDismissRequest = { confirmingKey = null },
                title = { Text("Remove $name?") },
                text = { Text("It will no longer be able to sync this project. Any data already downloaded will remain on it.") },
                confirmButton = {
                    TextButton(onClick = {
                        confirmingKey = null
                        removingKey = key.id
                        scope.launch {
                            try {
                                // Checked with GitHub again first: their access may be back since the list was read.
                                val outcome = ContributorRemoval.removeLeftover(context, project.projectId, owner, repo, key)
                                leftoverMessage(key, outcome, ::githubErrorMessage)?.let { output.add("Remove device", it) }
                            } catch (cancelled: CancellationException) {
                                throw cancelled
                            } catch (error: Exception) {
                                output.add("Remove device", Output.needsYou("Couldn't remove $name. Try again.", error.message ?: error::class.java.simpleName))
                            } finally {
                                removingKey = null
                                reload++
                            }
                        }
                    }) { Text("Remove", color = MaterialTheme.colorScheme.error) }
                },
                dismissButton = { TextButton(onClick = { confirmingKey = null }) { Text("Cancel") } },
            )
        }

        confirming?.let { contributor ->
            val invited = contributor is Contributor.Invited
            AlertDialog(
                onDismissRequest = { confirming = null },
                title = { Text(if (invited) "Cancel ${contributor.login}'s invitation?" else "Remove ${contributor.login}?") },
                text = { Text(removalWarning(contributor)) },
                confirmButton = {
                    TextButton(onClick = {
                        confirming = null
                        removing = contributor.login
                        scope.launch {
                            val label = if (invited) "Cancel invitation" else "Remove"
                            try {
                                // Runs to the end even if this page closes; the outcome is checked with GitHub.
                                val outcome = ContributorRemoval.remove(context, project.projectId, owner, repo, contributor)
                                output.add(label, removalMessage(contributor, outcome, ::githubErrorMessage))
                            } finally {
                                removing = null
                                reload++
                            }
                        }
                    }) { Text(if (invited) "Cancel invitation" else "Remove", color = MaterialTheme.colorScheme.error) }
                },
                dismissButton = { TextButton(onClick = { confirming = null }) { Text(if (invited) "Keep" else "Cancel") } },
            )
        }
    }
}

/** A contributor's row: what they are to the project. */
internal fun contributorRole(contributor: Contributor): String = when (contributor) {
    is Contributor.Invited -> "Invited, hasn't accepted yet"
    is Contributor.Member -> if (contributor.owner) "Owner" else "Contributor"
}

/** What removing [contributor] does, and what it can't undo. */
internal fun removalWarning(contributor: Contributor): String = when (contributor) {
    is Contributor.Invited -> "${contributor.login} won't be able to accept it. You can invite them again later."
    is Contributor.Member -> "${contributor.login} will no longer be able to sync this project. Any data already " +
        "downloaded will remain on ${contributor.login}'s devices."
}
