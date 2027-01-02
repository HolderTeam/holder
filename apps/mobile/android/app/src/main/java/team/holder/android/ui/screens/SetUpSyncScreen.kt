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
import androidx.compose.runtime.saveable.rememberSaveable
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
import team.holder.android.HolderSettings
import team.holder.android.GitSyncStatus
import team.holder.android.HolderProject
import team.holder.android.git.github.GitHubBackfill
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.HomeOnGitHub
import team.holder.android.ui.FirstTimeQuestion
import team.holder.android.ui.GitHubBackfillDialog
import team.holder.android.ui.HomeOnGitHubQuestion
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

/** Whether a project with a saved remote has synced with it: a push that went through, so the
 * remote holds the project. Null while that isn't known. A remote saved by a setup that stopped
 * before its first sync finished hasn't. */
internal fun hasSyncedWithRemote(status: GitSyncStatus?): Boolean? = status?.let { it.lastPushAt != null }

/** Setting up sync for a project kept on this device: a guided GitHub setup for most people,
 * and the Remote repository screen for anyone who wants their own Git server. */
@Composable
fun SetUpSyncScreen(
    projectId: String,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    onBack: () -> Unit,
    onAdvanced: () -> Unit,
    onUseMyHome: () -> Unit,
    onRecoveryFile: () -> Unit,
    onDone: () -> Unit,
    doneLabel: String? = null,
) {
    ProjectPage(projectId, "Set up sync", onBack) { project, output ->
        SetUpSyncContent(project, output, browserLauncher, onAdvanced, onUseMyHome, onRecoveryFile, onDone, doneLabel)
    }
}

@Composable
internal fun SetUpSyncContent(
    project: HolderProject,
    output: OutputLog,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
    onAdvanced: () -> Unit,
    onUseMyHome: () -> Unit,
    onRecoveryFile: () -> Unit,
    onDone: () -> Unit,
    doneLabel: String? = null,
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
    // Other projects kept on this phone only, offered at the end: null until read.
    var others by remember { mutableStateOf<List<HolderProject>?>(null) }
    var offeringOthers by remember { mutableStateOf(false) }
    suspend fun readOthers() {
        others = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrNull()
            ?.let(GitHubBackfill::eligibleProjects)
            ?.filter { it.projectId != project.projectId }
    }
    LaunchedEffect(finished) {
        if (!finished) return@LaunchedEffect
        readOthers()
    }

    // For a project whose remote is saved: whether it has synced with it yet.
    var synced by remember(project.gitRemoteUrl) { mutableStateOf<Boolean?>(null) }
    LaunchedEffect(project.projectId, project.gitRemoteUrl) {
        if (!project.gitRemoteUrl.isNullOrBlank()) {
            synced = hasSyncedWithRemote(
                runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }.getOrNull(),
            ) ?: false
        }
    }

    /** The first sync, given a few goes, then the finish. */
    suspend fun firstSync(thisRun: Int) {
        suspend fun sync() = withContext(Dispatchers.IO) { HolderNative.gitSyncNow(project.projectId) }
        var result = sync()
        // GitHub can take a moment to show a repository it has just made, or be having a busy day:
        // after a setup that may have felt long, give it the benefit of the doubt before asking.
        for (wait in FIRST_SYNC_RETRY_WAITS_MILLIS) {
            if (result.pullError == null && result.pushError == null) break
            output.add("Sync", syncNowOutput(result))
            delay(wait)
            result = sync()
        }
        output.add("Sync", syncNowOutput(result))
        if (thisRun != run) return
        if (result.pullError != null || result.pushError != null) {
            problem = "The repository is ready, but the first sync didn't finish. Try again in a moment."
            return
        }
        requestNotificationPermission()
        finished = true
    }

    // A Home on GitHub from another device, and what goes on if the person doesn't want it.
    var found by remember { mutableStateOf<Pair<HomeOnGitHub, () -> Unit>?>(null) }
    var knowsOfOther by rememberSaveable { mutableStateOf(false) }

    /** Whether the person is asked about such a Home first. */
    suspend fun asksAboutOther(home: HolderProject?, thenGoOn: () -> Unit): Boolean {
        if (home == null || knowsOfOther) return false
        val other = GitHubConnection.otherHome(context, home) ?: return false
        found = other to thenGoOn
        return true
    }

    suspend fun makeRepositoryAndSync(thisRun: Int, goOn: () -> Unit) {
        step = GuidedStep.MakeRepository
        if (asksAboutOther(project.takeIf { it.isHome }, goOn)) return
        if (thisRun != run) return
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
        firstSync(thisRun)
    }

    /** Takes the setup as far as it can go from [status]: signing in waits on the browser,
     * approving waits for GitHub's return, and the rest runs straight through. */
    suspend fun carryOn(thisRun: Int, status: GitHubStatus, openGitHub: Boolean, goOn: () -> Unit) {
        when (guidedStepFor(status)) {
            GuidedStep.SignIn -> {
                step = GuidedStep.SignIn
                when (val signedIn = GitHubConnection.connect(context, browserLauncher)) {
                    is GitHubResult.Failure -> problem = githubErrorMessage(signedIn.error)
                    is GitHubResult.Success -> if (thisRun == run && guidedStepFor(signedIn.value) != GuidedStep.SignIn) {
                        carryOn(thisRun, signedIn.value, openGitHub = true, goOn)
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
            GuidedStep.MakeRepository, GuidedStep.FirstSync -> makeRepositoryAndSync(thisRun, goOn)
            null -> problem = "Couldn't reach GitHub (${githubCheckFailureReason((status as GitHubStatus.Unchecked).reason)})."
        }
    }

    fun launchRun(action: suspend (Int) -> Unit) {
        val thisRun = ++run
        problem = null
        working = true
        scope.launch {
            try {
                action(thisRun)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                if (thisRun == run) problem = error.message ?: error::class.java.simpleName
            } finally {
                if (thisRun == run) working = false
            }
        }
    }

    fun start(fresh: Boolean, openGitHub: Boolean = true): Unit = launchRun { thisRun ->
        val status = if (fresh) GitHubConnection.status(context) else githubStatus
        carryOn(thisRun, status, openGitHub) { start(fresh = false) }
    }

    // Approving Holder happens on GitHub; once it returns connected, carry straight on.
    LaunchedEffect(githubStatus, step) {
        if (step == GuidedStep.Approve && !working && githubStatus is GitHubStatus.Connected) start(fresh = false)
    }

    var startsNew by rememberSaveable { mutableStateOf(false) }
    // What the person chose, while they're asked first.
    var chosen by remember { mutableStateOf<(() -> Unit)?>(null) }
    fun afterAsking(syncsHome: Boolean, action: () -> Unit) = if (startsNew || !syncsHome) action() else chosen = action
    chosen?.let { action ->
        FirstTimeQuestion(
            onStartNew = {
                startsNew = true
                chosen = null
                action()
            },
            onOtherDevice = {
                chosen = null
                onUseMyHome()
            },
            onRecoveryFile = {
                chosen = null
                onRecoveryFile()
            },
            onDismiss = { chosen = null },
        )
    }

    found?.let { (home, goOn) ->
        HomeOnGitHubQuestion(
            home,
            onUseIt = {
                found = null
                step = null
                onUseMyHome()
            },
            onRecoveryFile = {
                found = null
                step = null
                onRecoveryFile()
            },
            onStartNew = {
                knowsOfOther = true
                startsNew = true
                found = null
                goOn()
            },
            onDismiss = {
                found = null
                if (!finished) step = null
            },
        )
    }

    val waiting = others.orEmpty()
    var asking by remember { mutableStateOf(false) }
    fun offerOthers() {
        val home = waiting.firstOrNull { it.isHome }
        fun offer() = afterAsking(home != null) {
            offeringOthers = true
            // Seen and opened here, so Settings' one-time offer needn't ask again.
            scope.launch { HolderSettings.setGithubBackfillOfferShown(context, true) }
        }
        scope.launch {
            asking = true
            try {
                if (!asksAboutOther(home, ::offer)) offer()
            } finally {
                asking = false
            }
        }
    }
    if (offeringOthers && waiting.isNotEmpty()) {
        GitHubBackfillDialog(waiting, oneTime = false, startNow = waiting.size == 1, onFinished = {
            offeringOthers = false
            scope.launch { readOthers() }
        })
    }
    if (finished && step == null) {
        AllSet(project, waiting.size, asking, ::offerOthers, onDone, doneLabel)
        return
    }
    if (!project.gitRemoteUrl.isNullOrBlank() && step == null) {
        val where = remoteSummary(project.gitRemoteUrl)
        when (synced) {
            null -> Text("Checking…")
            true -> {
                Text("This project already syncs with $where.")
                Button(onClick = onDone, modifier = Modifier.padding(top = 12.dp)) { Text(doneLabel ?: "Open \"${project.name}\"") }
            }
            false -> {
                Text("\"${project.name}\" is set up to sync with $where, but hasn't synced yet.")
                problem?.let { message ->
                    Text(message, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 12.dp))
                }
                Button(
                    onClick = { launchRun { thisRun -> firstSync(thisRun) } },
                    enabled = !working,
                    modifier = Modifier.padding(top = 12.dp),
                ) {
                    if (working) {
                        CircularProgressIndicator(modifier = Modifier.size(18.dp), strokeWidth = 2.dp)
                    } else {
                        Text("Sync now")
                    }
                }
            }
        }
        return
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
                // Checking GitHub happens before any step shows, so its progress and any
                // failure show here.
                problem?.let { message ->
                    Text(message, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 12.dp))
                }
                Button(onClick = { afterAsking(project.isHome) { start(fresh = true) } }, enabled = !working, modifier = Modifier.padding(top = 12.dp)) {
                    if (working) {
                        CircularProgressIndicator(modifier = Modifier.size(18.dp), strokeWidth = 2.dp)
                    } else {
                        Text(if (problem == null) "Start" else "Try again")
                    }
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
                TextButton(onClick = { afterAsking(project.isHome, onAdvanced) }, modifier = Modifier.padding(top = 4.dp)) { Text("Configure a Git repo") }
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
        AllSet(project, waiting.size, asking, ::offerOthers, onDone, doneLabel, modifier = Modifier.padding(top = 24.dp))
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
            // The remote is saved by then: only the sync needs another go, not GitHub's side.
            current == GuidedStep.FirstSync -> Button(onClick = { launchRun { thisRun -> firstSync(thisRun) } }) { Text("Try again") }
            else -> Button(onClick = { start(fresh = true) }) { Text("Try again") }
        }
    }
    if (!working) {
        TextButton(onClick = onAdvanced, modifier = Modifier.padding(top = 8.dp)) { Text("Configure a Git repo instead") }
    }
}

/** What is and isn't safe once a project is on a server: the server can't read an encrypted one,
 * and without its key nor can the person who lost their only device. */
internal fun whatIsSafe(encrypted: Boolean): String = if (encrypted) {
    "Your cards are locked before they leave this phone, so GitHub can't read them. Without a key, neither can you: " +
        "if this is the only device with this project, use \"Export recovery key\" in its settings and keep the key somewhere else."
} else {
    "This project isn't encrypted, so anyone who can open its repository can read it."
}

/** The end of a setup: the project syncs, and the way into it. With [others] projects still kept
 * on this phone only, syncing them is the next thing to do, and opening the project waits. */
@Composable
private fun AllSet(project: HolderProject, others: Int, asking: Boolean, onSyncOthers: () -> Unit, onDone: () -> Unit, doneLabel: String?, modifier: Modifier = Modifier) {
    Column(modifier = modifier) {
        Text("You're all set", style = MaterialTheme.typography.titleMedium)
        Text(
            "\"${project.name}\" is now kept safe on GitHub, and Holder keeps it in sync by itself." +
                if (others == 0 && doneLabel == null) " Well done. Sync setup is complete. Go create cards and explore your ideas." else "",
            modifier = Modifier.padding(top = 8.dp),
        )
        Text(whatIsSafe(project.privacyMode == "encrypted_git"), modifier = Modifier.padding(top = 8.dp))
        val open = doneLabel ?: "Open \"${project.name}\""
        if (others > 0) {
            Text(
                if (others == 1) "You have 1 other project kept only on this phone." else "You have $others other projects kept only on this phone.",
                modifier = Modifier.padding(top = 16.dp),
            )
            Button(onClick = onSyncOthers, enabled = !asking, modifier = Modifier.padding(top = 12.dp)) {
                Text(if (asking) "Asking GitHub…" else if (others == 1) "Sync it too" else "Sync them too")
            }
            TextButton(onClick = onDone) { Text(open) }
        } else {
            Button(onClick = onDone, modifier = Modifier.padding(top = 16.dp)) { Text(open) }
        }
    }
}
