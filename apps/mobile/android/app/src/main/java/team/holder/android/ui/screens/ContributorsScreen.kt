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
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.git.github.Contributor
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.sync.DeviceRequestCheck
import team.holder.android.ui.Output
import team.holder.android.ui.githubErrorMessage

/** Who can work on a GitHub project, for its owner to remove someone or cancel an invitation. */
@Composable
fun ContributorsScreen(projectId: String, onBack: () -> Unit) {
    ProjectPage(projectId, "Contributors", onBack, contentPadding = PaddingValues(vertical = 8.dp)) { project, output ->
        val context = LocalContext.current
        val scope = rememberCoroutineScope()
        val repository = project.gitRemoteUrl?.let(::parseGitHubOwnerRepo)
        var contributors by remember(projectId) { mutableStateOf<GitHubResult<List<Contributor>>?>(null) }
        var reload by remember(projectId) { mutableIntStateOf(0) }
        var confirming by remember { mutableStateOf<Contributor?>(null) }
        // Whoever is being removed, so their row says so while the others wait.
        var removing by remember { mutableStateOf<String?>(null) }
        val inset = Modifier.padding(horizontal = 16.dp)

        if (repository == null) {
            Text("This project isn't on GitHub, so its contributors are managed where it's hosted.", modifier = inset)
            return@ProjectPage
        }
        val (owner, repo) = repository
        LaunchedEffect(reload, owner, repo) {
            contributors = try {
                GitHubConnection.contributors(context, owner, repo)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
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

        confirming?.let { contributor ->
            val invited = contributor is Contributor.Invited
            AlertDialog(
                onDismissRequest = { confirming = null },
                title = { Text(if (invited) "Cancel ${contributor.login}'s invitation?" else "Remove ${contributor.login}?") },
                text = { Text(removalWarning(contributor, project.name)) },
                confirmButton = {
                    TextButton(onClick = {
                        confirming = null
                        removing = contributor.login
                        scope.launch {
                            val label = if (invited) "Cancel invitation" else "Remove"
                            try {
                                when (val removed = GitHubConnection.removeContributor(context, owner, repo, contributor)) {
                                    is GitHubResult.Failure -> output.add(
                                        label,
                                        Output.needsYou("Couldn't remove ${contributor.login}: ${githubErrorMessage(removed.error)}"),
                                    )
                                    is GitHubResult.Success -> {
                                        output.add(label, Output.done(if (invited) "Cancelled ${contributor.login}'s invitation." else "Removed ${contributor.login}."))
                                        // Their devices too, now rather than at the next check.
                                        if (!invited) {
                                            withContext(Dispatchers.IO) { DeviceRequestCheck.removeLostDevices(context, project, "$owner/$repo") }
                                        }
                                    }
                                }
                            } catch (cancelled: CancellationException) {
                                throw cancelled
                            } catch (error: Exception) {
                                output.add(label, Output.needsYou("Couldn't remove ${contributor.login}.", error.message ?: error::class.java.simpleName))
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
internal fun removalWarning(contributor: Contributor, projectName: String): String = when (contributor) {
    is Contributor.Invited -> "${contributor.login} won't be able to accept it. You can invite them again later."
    is Contributor.Member -> "${contributor.login} won't be able to sync $projectName any more, and Holder removes their " +
        "devices' access. Anything already on their devices stays there."
}
