package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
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
import androidx.compose.foundation.layout.Spacer
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.ui.Output
import team.holder.android.ui.OutputLog
import team.holder.android.ui.githubCheckFailureReason
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.openUrlExternally
import team.holder.android.ui.rememberSyncNotificationPermissionRequest

/** How long to wait before each retry of a first sync that failed. */
private val FIRST_SYNC_RETRY_WAITS_MILLIS = listOf(3_000L, 5_000L)

/** The guided setup's steps, in order. */
internal enum class GuidedStep(val label: String) {
    SignIn("Sign in to GitHub"),
    Approve("Let Holder keep projects on your GitHub"),
    MakeRepository("Make a private repository for this project"),
    FirstSync("Sync for the first time"),
}

/** Where the guided setup carries on from, given what GitHub says: null when GitHub couldn't
 * be checked, so there's nothing to do but try again. */
internal fun guidedStepFor(status: GitHubStatus): GuidedStep? = when (status) {
    GitHubStatus.NotConnected, is GitHubStatus.AuthorizationRequired -> GuidedStep.SignIn
    is GitHubStatus.InstallationRequired -> GuidedStep.Approve
    is GitHubStatus.Connected -> GuidedStep.MakeRepository
    is GitHubStatus.Unchecked -> null
}

/** Setting up sync for a project kept on this device: a guided GitHub setup for most people,
 * and the Remote repository screen for anyone who wants their own Git server. */
@Composable
fun SetUpSyncScreen(
    projectId: String,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    onBack: () -> Unit,
    onAdvanced: () -> Unit,
    onDone: () -> Unit,
) {
    ProjectPage(projectId, "Set up sync", onBack) { project, output ->
        SetUpSyncContent(project, output, browserLauncher, onAdvanced, onDone)
    }
}

@Composable
private fun SetUpSyncContent(
    project: HolderProject,
    output: OutputLog,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    onAdvanced: () -> Unit,
    onDone: () -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val requestNotificationPermission = rememberSyncNotificationPermissionRequest()
    val githubStatus by GitHubConnection.statusFlow.collectAsState()

    // The step under way, or reached; null until the guided setup starts.
    var step by remember { mutableStateOf<GuidedStep?>(null) }
    var working by remember { mutableStateOf(false) }
    var problem by remember { mutableStateOf<String?>(null) }
    // Advanced by each run and by Cancel, so a superseded run leaves the screen alone.
    var run by remember { mutableIntStateOf(0) }
    var finished by remember { mutableStateOf(false) }

    if (!project.gitRemoteUrl.isNullOrBlank()) {
        Text("This project already syncs with ${remoteSummary(project.gitRemoteUrl)}.")
        Button(onClick = onDone, modifier = Modifier.padding(top = 12.dp)) { Text("Open \"${project.name}\"") }
        return
    }

    suspend fun makeRepositoryAndSync(thisRun: Int) {
        step = GuidedStep.MakeRepository
        when (val made = GitHubConnection.ensureProjectRepo(context, project, private = true)) {
            is GitHubResult.Failure -> {
                problem = githubErrorMessage(made.error)
                output.add("Repository", Output.needsYou("Couldn't make the repository.", problem))
                return
            }
            is GitHubResult.Success -> {
                if (thisRun != run) return
                withContext(Dispatchers.IO) { HolderNative.updateProjectGitRemote(project.projectId, made.value) }
                output.add("Repository", Output.done("Made ${made.value} and saved it as this project's remote."))
            }
        }
        step = GuidedStep.FirstSync
        suspend fun sync() = withContext(Dispatchers.IO) { HolderNative.gitSyncNow(project.projectId) }
        var synced = sync()
        // GitHub can take a moment to accept a key it has just been given, or be having a busy day:
        // after a setup that may have felt long, give it the benefit of the doubt before asking.
        for (wait in FIRST_SYNC_RETRY_WAITS_MILLIS) {
            if (synced.pullError == null && synced.pushError == null) break
            output.add("Sync", syncNowOutput(synced))
            delay(wait)
            synced = sync()
        }
        output.add("Sync", syncNowOutput(synced))
        if (thisRun != run) return
        if (synced.pullError != null || synced.pushError != null) {
            problem = "The repository is ready, but the first sync didn't finish. Try again in a moment."
            return
        }
        requestNotificationPermission()
        finished = true
    }

    /** Takes the setup as far as it can go from [status]: signing in waits on the browser,
     * approving waits for GitHub's return, and the rest runs straight through. */
    suspend fun carryOn(thisRun: Int, status: GitHubStatus, openGitHub: Boolean) {
        when (guidedStepFor(status)) {
            GuidedStep.SignIn -> {
                step = GuidedStep.SignIn
                when (val signedIn = GitHubConnection.connect(context, browserLauncher)) {
                    is GitHubResult.Failure -> problem = githubErrorMessage(signedIn.error)
                    is GitHubResult.Success -> if (thisRun == run && guidedStepFor(signedIn.value) != GuidedStep.SignIn) {
                        carryOn(thisRun, signedIn.value, openGitHub = true)
                    }
                }
            }
            GuidedStep.Approve -> {
                step = GuidedStep.Approve
                if (!openGitHub) {
                    problem = "GitHub doesn't show Holder on your account yet."
                    return
                }
                // GitHub's return reaches MainActivity, which updates statusFlow; the effect
                // below carries on from there.
                val state = GitHubConnection.beginInstallationReturn()
                openUrlExternally(context, "${(status as GitHubStatus.InstallationRequired).installUrl}/installations/new?state=$state")
            }
            GuidedStep.MakeRepository, GuidedStep.FirstSync -> makeRepositoryAndSync(thisRun)
            null -> problem = "Couldn't reach GitHub (${githubCheckFailureReason((status as GitHubStatus.Unchecked).reason)})."
        }
    }

    fun start(fresh: Boolean, openGitHub: Boolean = true) {
        val thisRun = ++run
        problem = null
        working = true
        scope.launch {
            try {
                val status = if (fresh) GitHubConnection.status(context) else githubStatus
                carryOn(thisRun, status, openGitHub)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                if (thisRun == run) problem = error.message ?: error::class.java.simpleName
            } finally {
                if (thisRun == run) working = false
            }
        }
    }

    // Approving Holder happens on GitHub; once it returns connected, carry straight on.
    LaunchedEffect(githubStatus, step) {
        if (step == GuidedStep.Approve && !working && githubStatus is GitHubStatus.Connected) start(fresh = false)
    }

    val current = step
    if (current == null) {
        OutlinedCard(modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(16.dp)) {
                Text("Guided Setup (Recommended)", style = MaterialTheme.typography.titleMedium)
                Text(
                    "Holder's sync uses GitHub, a free online service owned by Microsoft.",
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 4.dp),
                )
                Text(
                    "We'll create a free account using your Google Account or email address (or use an existing " +
                        "GitHub account).",
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 8.dp),
                )
                Button(onClick = { start(fresh = true) }, modifier = Modifier.padding(top = 12.dp)) {
                    Text("Start")
                }
            }
        }
        OutlinedCard(modifier = Modifier.fillMaxWidth().padding(top = 12.dp)) {
            Column(modifier = Modifier.padding(16.dp)) {
                Text("Manual Setup (Advanced)", style = MaterialTheme.typography.titleMedium)
                Text(
                    "Holder is for everyone, so we don't expect you to know Git. However, if you are confident with Git " +
                        "(e.g. you are a software engineer) and want a non-default setup, you can bring your own Git " +
                        "repository.",
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 4.dp),
                )
                Text(
                    "Your repository can be hosted on GitHub, another Git provider or your own self-hosted Git server " +
                        "(e.g. Gitea). You'll need its address and will need to authorise this device's SSH key using " +
                        "the appropriate web or command-line interface for your setup.",
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 8.dp),
                )
                TextButton(onClick = onAdvanced, modifier = Modifier.padding(top = 4.dp)) { Text("Configure a Git repo") }
            }
        }
        return
    }

    Text("Setting up sync with GitHub", style = MaterialTheme.typography.titleMedium)
    GuidedStep.entries.forEach { each ->
        val done = finished || each.ordinal < current.ordinal
        val here = !finished && each == current
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 12.dp)) {
            when {
                here && working -> CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
                done -> Text("✓", color = MaterialTheme.colorScheme.primary, modifier = Modifier.width(20.dp))
                else -> Text("${each.ordinal + 1}", color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.width(20.dp))
            }
            Spacer(modifier = Modifier.width(12.dp))
            Text(
                each.label,
                color = if (done || here) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        if (here && each == GuidedStep.Approve && !working && problem == null) {
            Text(
                "On GitHub, choose your account and press Install. Holder carries on when you come back.",
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(start = 32.dp, top = 4.dp),
            )
        }
    }
    if (finished) {
        Text("You're all set", style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 24.dp))
        Text(
            "\"${project.name}\" is now kept safe on GitHub, and Holder keeps it in sync by itself. Well done. Sync setup is finished. Go create cards and explore your ideas.",
            modifier = Modifier.padding(top = 8.dp),
        )
        Button(onClick = onDone, modifier = Modifier.padding(top = 16.dp)) { Text("Open \"${project.name}\"") }
        return
    }
    problem?.let { message ->
        Text(message, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 16.dp))
    }
    Row(modifier = Modifier.padding(top = 16.dp), verticalAlignment = Alignment.CenterVertically) {
        when {
            working && current == GuidedStep.SignIn -> TextButton(onClick = {
                run++
                working = false
                scope.launch { GitHubConnection.cancelConnect() }
            }) { Text("Cancel sign-in") }
            working -> Unit
            current == GuidedStep.Approve && problem == null -> {
                Button(onClick = { start(fresh = true, openGitHub = false) }) { Text("I've done it") }
                TextButton(onClick = { start(fresh = false) }) { Text("Open GitHub again") }
            }
            else -> Button(onClick = { start(fresh = true) }) { Text("Try again") }
        }
    }
    if (!working) {
        TextButton(onClick = onAdvanced, modifier = Modifier.padding(top = 8.dp)) { Text("Configure a Git repo instead") }
    }
}
