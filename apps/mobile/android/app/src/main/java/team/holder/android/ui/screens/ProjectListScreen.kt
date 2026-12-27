package team.holder.android.ui.screens


import android.widget.Toast
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.pulltorefresh.PullToRefreshBox
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.GitSyncStatus
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.HolderSettings
import team.holder.android.R
import team.holder.android.contract.ListCardsOrder
import team.holder.android.contract.MissingProject
import team.holder.android.contract.ProjectCardActivity
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.sync.syncNow
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.HelpBox
import team.holder.android.ui.LoadState
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.TextInputDialog
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.rememberHelpState
import team.holder.android.ui.rememberLocalNetworkPermission

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ProjectListScreen(
    onProjectClick: (HolderProject) -> Unit,
    onGitSyncClick: (HolderProject) -> Unit,
    onShareProjectClick: (HolderProject) -> Unit,
    onProjectSettingsClick: (HolderProject) -> Unit,
    onRecoverProjectClick: () -> Unit,
    onSettingsClick: () -> Unit,
    /** Search across every project, as from the start screen. */
    onSearchClick: () -> Unit = {},
    /** Back to the start screen; null hides the arrow (the list is then the root). */
    onBack: (() -> Unit)? = null,
    startCreating: Boolean = false,
    // The pencil: write a card where the start page writes, with its project picker to change it.
    onWriteCard: () -> Unit = {},
) {
    val context = LocalContext.current
    var state by remember { mutableStateOf<LoadState<List<HolderProject>>>(LoadState.Loading) }
    // Saveable, so turning the phone doesn't reopen the dialog once it's been closed.
    var showCreateDialog by rememberSaveable { mutableStateOf(startCreating) }
    var menuOpenFor by remember { mutableStateOf<String?>(null) }
    // Guards project creation against double-tap: a second tap can reach the
    // same dialog button before recomposition dismisses it, re-running onConfirm.
    var isSubmitting by remember { mutableStateOf(false) }
    // Whether the New Project dialog should even offer the "keep this on device only"
    // choice -- see GITHUB_INTEGRATION_ANDROID_PLAN.md's wiring point 2: nothing to opt out
    // of if GitHub was never connected in the first place. A stale value between GitHub
    // connect/disconnect and this screen's next load is a minor UX gap, not a correctness
    // one -- ensureProjectRepo below still fails cleanly (AuthorizationRequired) if it does.
    var githubConnected by remember { mutableStateOf(false) }
    // A dismissible summary of the one thing that can go wrong silently otherwise: local
    // project creation always succeeds even if the GitHub half doesn't, and a user who
    // never notices that isn't actually getting the backup they think they are.
    var githubSyncNotice by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()

    // Each synced project's status, read after the list so the list never waits for it.
    var syncStatuses by remember { mutableStateOf<Map<String, GitSyncStatus>>(emptyMap()) }
    var activityByProject by remember { mutableStateOf<Map<String, ProjectCardActivity>>(emptyMap()) }
    // Each project's most recently edited card titles, so it can be recognised by what's in it.
    var recentTitles by remember { mutableStateOf<Map<String, List<String>>>(emptyMap()) }
    var missing by remember { mutableStateOf<List<MissingProject>>(emptyList()) }
    var showMissing by rememberSaveable { mutableStateOf(false) }
    var bringingBack by remember { mutableStateOf(false) }
    var missingProblem by remember { mutableStateOf<String?>(null) }
    // "What is a Project?" starts open the first few times, then folds down to a link.
    val help = rememberHelpState("project")
    var nowSeconds by remember { mutableLongStateOf(System.currentTimeMillis() / 1000) }
    var syncing by remember { mutableStateOf(false) }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)

    suspend fun refreshSyncStatuses(projects: List<HolderProject>) {
        for (project in projects.filterNot { it.gitRemoteUrl.isNullOrBlank() }) {
            runCatching { withContext(Dispatchers.IO) { HolderNative.gitSyncStatus(project.projectId) } }
                .onSuccess { syncStatuses = syncStatuses + (project.projectId to it) }
        }
    }

    suspend fun refresh() {
        nowSeconds = System.currentTimeMillis() / 1000
        state = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listProjects() }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
        // What's shown under each name, read after the list itself, so the list never waits for it.
        runCatching { withContext(Dispatchers.IO) { HolderNative.listProjectActivity() } }
            .onSuccess { activityByProject = it }
        runCatching { withContext(Dispatchers.IO) { HolderNative.listMissingProjects() } }
            .onSuccess { missing = notInTheList(it) }
        (state as? LoadState.Success)?.value?.let { projects ->
            runCatching { withContext(Dispatchers.IO) { projectRecentTitles(projects) } }
                .onSuccess { recentTitles = it }
        }
        (state as? LoadState.Success)?.value?.let { refreshSyncStatuses(it) }
    }

    LaunchedEffect(Unit) {
        githubConnected = runCatching { GitHubConnection.status(context) }.getOrNull() is GitHubStatus.Connected
    }
    // Read again on returning to the list, as after editing a card or syncing, and every minute
    // while it's open: "Edited 5 minutes ago" has to keep counting.
    LifecycleResumeEffect(Unit) {
        val job = scope.launch {
            while (true) {
                refresh()
                delay(60_000)
            }
        }
        onPauseOrDispose { job.cancel() }
    }

    Scaffold(
        floatingActionButton = {
            FloatingActionButton(onClick = onWriteCard) {
                Icon(Icons.Filled.Edit, contentDescription = "Write a card")
            }
        },
        topBar = {
            TopAppBar(
                title = { Text(if (onBack != null) "Projects" else "Holder") },
                navigationIcon = {
                    if (onBack != null) {
                        IconButton(onClick = onBack) {
                            Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                        }
                    }
                },
                actions = {
                    IconButton(onClick = onSearchClick) {
                        Icon(Icons.Filled.Search, contentDescription = "Search")
                    }
                    IconButton(onClick = onSettingsClick) {
                        Icon(Icons.Filled.Settings, contentDescription = "Settings")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(modifier = Modifier.padding(innerPadding).fillMaxSize()) {
            githubSyncNotice?.let { notice ->
                Row(
                    modifier = Modifier.fillMaxWidth().padding(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(notice, style = MaterialTheme.typography.bodySmall, modifier = Modifier.weight(1f))
                    IconButton(onClick = { githubSyncNotice = null }) {
                        Icon(Icons.Filled.Close, contentDescription = "Dismiss")
                    }
                }
            }

            // weight(1f), not just a bare Box, so CenteredMessage's own fillMaxSize() and the
            // LazyColumn's scrolling both get the actual remaining bounded height to work
            // with -- the notice banner above (when present) is the only sibling competing
            // for space in this Column.
            // Pulling the list down syncs every project with a remote now.
            PullToRefreshBox(
                isRefreshing = syncing,
                onRefresh = {
                    syncing = true
                    scope.launch {
                        val blocked = syncNow((state as? LoadState.Success)?.value.orEmpty(), localNetwork)
                        refresh()
                        syncing = false
                        blocked?.let { Toast.makeText(context, it, Toast.LENGTH_LONG).show() }
                    }
                },
                modifier = Modifier.weight(1f).fillMaxWidth(),
            ) {
                when (val current = state) {
                    is LoadState.Loading -> CenteredMessage {
                        CircularProgressIndicator()
                    }
                    is LoadState.Error -> CenteredMessage {
                        Text("Failed to load projects: ${current.message}")
                    }
                    is LoadState.Success -> {
                        if (current.value.isEmpty()) {
                            // Importing a project onto a fresh device -- or a device that
                            // simply doesn't have this particular project yet -- is the likely
                            // next action right here, so it gets a real button in exactly this
                            // moment instead of a permanent top-bar icon competing with
                            // Settings on every screen open. It's still reachable afterward via
                            // Settings (see SettingsScreen's own "Import Project" row) for the
                            // less common case of importing onto a device with other projects
                            // already on it.
                            CenteredMessage {
                                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                                    Text("No projects yet")
                                    NewProjectButton(onClick = { showCreateDialog = true }, modifier = Modifier.padding(top = 8.dp))
                                    TextButton(onClick = onRecoverProjectClick) {
                                        Icon(
                                            painterResource(R.drawable.ic_restore),
                                            contentDescription = null,
                                            modifier = Modifier.padding(end = 8.dp),
                                        )
                                        Text("Import a project")
                                    }
                                }
                            }
                        } else {
                            // Room at the end so the pencil never covers the help.
                            LazyColumn(contentPadding = PaddingValues(top = 6.dp, bottom = 88.dp)) {
                                items(current.value, key = { it.projectId }) { project ->
                                    val cards = activityByProject[project.projectId]
                                    val activity = projectActivity(
                                        cards?.cardCount,
                                        cards?.lastCardChangeAt,
                                        syncStatuses[project.projectId].takeUnless { project.gitRemoteUrl.isNullOrBlank() },
                                        nowSeconds,
                                        onlyHere = project.gitRemoteUrl.isNullOrBlank(),
                                    )
                                    val titles = recentTitles[project.projectId].orEmpty()
                                    OutlinedCard(
                                        onClick = { onProjectClick(project) },
                                        modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp),
                                    ) {
                                    ListItem(
                                        colors = ListItemDefaults.colors(containerColor = Color.Transparent),
                                        content = {
                                            Column {
                                                Row(verticalAlignment = Alignment.CenterVertically) {
                                                    Text(
                                                        project.name,
                                                        style = MaterialTheme.typography.titleMedium,
                                                        maxLines = 1,
                                                        overflow = TextOverflow.Ellipsis,
                                                        modifier = Modifier.weight(1f, fill = false),
                                                    )
                                                    if (project.privacyMode == "encrypted_git") {
                                                        Icon(
                                                            Icons.Filled.Lock,
                                                            contentDescription = "Encrypted",
                                                            tint = MaterialTheme.colorScheme.onSurfaceVariant,
                                                            modifier = Modifier.padding(start = 6.dp).size(16.dp),
                                                        )
                                                    }
                                                }
                                                Text(
                                                    // Blank until something is known, keeping the row's height.
                                                    buildAnnotatedString {
                                                        activity.edited?.let { append(it) }
                                                        activity.sync?.let { sync ->
                                                            if (activity.edited != null) append(" · ")
                                                            if (activity.syncNeedsYou) {
                                                                withStyle(SpanStyle(color = MaterialTheme.colorScheme.error)) { append(sync) }
                                                            } else {
                                                                append(sync)
                                                            }
                                                        }
                                                    },
                                                    style = MaterialTheme.typography.bodySmall,
                                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis,
                                                )
                                            }
                                        },
                                        trailingContent = {
                                            // The Box, not just the IconButton, is what DropdownMenu
                                            // anchors to -- keeping it scoped to just the button
                                            // (rather than wrapping the whole row, which anchored
                                            // the menu to the row's own top-start instead of where
                                            // the button actually is) is what makes the menu open
                                            // under the button itself.
                                            Box {
                                                IconButton(onClick = { menuOpenFor = project.projectId }) {
                                                    Icon(
                                                        Icons.Filled.MoreVert,
                                                        contentDescription = "More options for ${project.name}",
                                                    )
                                                }
                                                DropdownMenu(
                                                    expanded = menuOpenFor == project.projectId,
                                                    onDismissRequest = { menuOpenFor = null },
                                                ) {
                                                    DropdownMenuItem(
                                                        text = { Text("Sync") },
                                                        onClick = {
                                                            menuOpenFor = null
                                                            onGitSyncClick(project)
                                                        },
                                                    )
                                                    DropdownMenuItem(
                                                        text = { Text("Share project") },
                                                        onClick = {
                                                            menuOpenFor = null
                                                            onShareProjectClick(project)
                                                        },
                                                    )
                                                    HorizontalDivider()
                                                    DropdownMenuItem(
                                                        text = { Text("Project settings") },
                                                        onClick = {
                                                            menuOpenFor = null
                                                            onProjectSettingsClick(project)
                                                        },
                                                    )
                                                }
                                            }
                                        },
                                    )
                                    if (titles.isNotEmpty()) {
                                        Column(
                                            Modifier.padding(start = 16.dp, end = 16.dp, bottom = 12.dp),
                                            verticalArrangement = Arrangement.spacedBy(2.dp),
                                        ) {
                                            titles.forEach { title ->
                                                Text(
                                                    title.ifBlank { "Untitled" },
                                                    style = MaterialTheme.typography.bodyMedium,
                                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis,
                                                )
                                            }
                                        }
                                    }
                                    }
                                }
                                // New project is the row after the last project, where the new one
                                // will appear: the round button in the corner is the pencil, which
                                // everywhere means write a card.
                                item(key = "new-project") {
                                    NewProjectButton(
                                        onClick = { showCreateDialog = true },
                                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 2.dp),
                                    )
                                }
                                item(key = "project-help") {
                                    Column(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp)) {
                                        if (missing.isNotEmpty()) {
                                            TextButton(onClick = { showMissing = true }) { Text(missingProjectsLabel(missing.size)) }
                                        }
                                        HelpBox(help, "What is a Project?", PROJECT_HELP)
                                        TextButton(onClick = onRecoverProjectClick) {
                                            Icon(
                                                painterResource(R.drawable.ic_restore),
                                                contentDescription = null,
                                                modifier = Modifier.padding(end = 8.dp),
                                            )
                                            Text("Import a project")
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (showMissing) {
        MissingProjectsDialog(
            missing = missing,
            busy = bringingBack,
            problem = missingProblem,
            onBringBack = { project ->
                if (!bringingBack) {
                    bringingBack = true
                    missingProblem = null
                    scope.launch {
                        runCatching { withContext(Dispatchers.IO) { HolderNative.openMissingProject(project.projectId) } }
                            .onSuccess { opened ->
                                // Its row says so if its cards can't be fetched yet.
                                val blocked = syncNow(listOf(opened), localNetwork)
                                refresh()
                                if (missing.isEmpty()) showMissing = false
                                blocked?.let { Toast.makeText(context, it, Toast.LENGTH_LONG).show() }
                            }
                            .onFailure { missingProblem = "Couldn't bring it back: ${it.message}" }
                        bringingBack = false
                    }
                }
            },
            onDismiss = {
                showMissing = false
                missingProblem = null
            },
        )
    }

    if (showCreateDialog) {
        // Scoped to this block, not hoisted with the rest of this screen's state -- resets to
        // these defaults every time the dialog is freshly opened, which is what we want (no
        // reason a previous choice should carry over to the next project). Opinionated
        // defaults, invisible unless "Custom options" is expanded: a non-technical user never
        // needs to know these decisions exist at all.
        var customOptionsExpanded by remember { mutableStateOf(false) }
        var isEncrypted by remember { mutableStateOf(true) }
        var isSynced by remember { mutableStateOf(true) }
        var isPrivateRepo by remember { mutableStateOf(true) }
        TextInputDialog(
            title = "New Project",
            label = "Name",
            confirmLabel = "Create",
            onConfirm = { name ->
                if (!isSubmitting) {
                    isSubmitting = true
                    showCreateDialog = false
                    scope.launch {
                        val created = runCatching {
                            withContext(Dispatchers.IO) {
                                HolderNative.createProject(name, if (isEncrypted) "encrypted_git" else "plain")
                            }
                        }.getOrNull()
                        // Remote-backed by default once GitHub is connected -- see the plan's
                        // wiring point 2 for why this decision happens before any GitHub call
                        // rather than create-then-offer-to-undo.
                        if (created != null && githubConnected && isSynced) {
                            githubSyncNotice = null
                            when (val repoResult = GitHubConnection.ensureProjectRepo(context, created, private = isPrivateRepo)) {
                                is GitHubResult.Success -> {
                                    runCatching {
                                        withContext(Dispatchers.IO) {
                                            HolderNative.updateProjectGitRemote(created.projectId, repoResult.value)
                                        }
                                    }.onFailure { failure ->
                                        githubSyncNotice = "Created a GitHub repository for \"${created.name}\", " +
                                            "but couldn't link it: ${failure.message}"
                                    }
                                }
                                is GitHubResult.Failure -> {
                                    githubSyncNotice = "\"${created.name}\" was created, but GitHub backup " +
                                        "didn't finish: ${githubErrorMessage(repoResult.error)}"
                                }
                            }
                        }
                        isSubmitting = false
                        refresh()
                    }
                }
            },
            onDismiss = { showCreateDialog = false },
            extraContent = {
                Column {
                    TextButton(onClick = { customOptionsExpanded = !customOptionsExpanded }) {
                        Text(if (customOptionsExpanded) "Custom options ▾" else "Custom options ▸")
                    }
                    if (customOptionsExpanded) {
                        Text("Card body", style = MaterialTheme.typography.titleSmall)
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            RadioButton(selected = isEncrypted, onClick = { isEncrypted = true })
                            Text("Encrypted (Recommended)")
                        }
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            RadioButton(selected = !isEncrypted, onClick = { isEncrypted = false })
                            Text("Plain text")
                        }
                        Text(
                            "Choose plain text if you want to open and edit your cards with " +
                                "other software. Be careful not to store sensitive information " +
                                "(passwords, personal data, private secrets) in plain-text cards.",
                            style = MaterialTheme.typography.bodySmall,
                        )

                        if (githubConnected) {
                            Text(
                                "Project Sync",
                                style = MaterialTheme.typography.titleSmall,
                                modifier = Modifier.padding(top = 12.dp),
                            )
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                RadioButton(selected = isSynced, onClick = { isSynced = true })
                                Text("Synced (Recommended)")
                            }
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                RadioButton(selected = !isSynced, onClick = { isSynced = false })
                                Text("Device only")
                            }
                            Text(
                                "Keep this project available for syncing with your other devices.",
                                style = MaterialTheme.typography.bodySmall,
                            )

                            if (isSynced) {
                                Text(
                                    "Visibility",
                                    style = MaterialTheme.typography.titleSmall,
                                    modifier = Modifier.padding(top = 12.dp),
                                )
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    RadioButton(selected = isPrivateRepo, onClick = { isPrivateRepo = true })
                                    Text("Private (Recommended)")
                                }
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    RadioButton(selected = !isPrivateRepo, onClick = { isPrivateRepo = false })
                                    Text("Public")
                                }
                                Text(
                                    "A public project can be viewed by anyone on the web. This " +
                                        "is usually most useful with plain-text cards.",
                                    style = MaterialTheme.typography.bodySmall,
                                )
                            }
                        }
                    }
                }
            },
            pinnedContent = when {
                githubConnected && !isSynced -> {
                    {
                        Text(
                            "You won't be able to sync this project with your laptop or other " +
                                "devices, or share it with family or friends — it will only " +
                                "exist on this device. If this device is lost, damaged, or " +
                                "reset, there's no copy to recover it from, unless Android's " +
                                "own device backup happens to have one.",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.error,
                            modifier = Modifier.padding(top = 8.dp),
                        )
                    }
                }
                isSynced && !isPrivateRepo -> {
                    {
                        Text(
                            if (isEncrypted) {
                                "Your project's name and other metadata will still be visible " +
                                    "to anyone who can see your Git repository, even though its " +
                                    "cards are encrypted. This can be a legitimate choice with a " +
                                    "self-hosted Git server on a private network, but it is an " +
                                    "unusual combination, so think carefully before choosing it."
                            } else {
                                "Everything in this project — card titles, content, and " +
                                    "metadata — will be visible to anyone who can see your Git " +
                                    "repository. Make sure nothing sensitive ends up here. This " +
                                    "project's repository will be created on GitHub, a public " +
                                    "website — anyone can browse to it, even without a GitHub " +
                                    "account."
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.error,
                            modifier = Modifier.padding(top = 8.dp),
                        )
                    }
                }
                isSynced && isPrivateRepo && !isEncrypted -> {
                    {
                        Text(
                            "Your cards will be stored as plaintext on GitHub's servers — " +
                                "readable by GitHub itself and anyone you later grant " +
                                "repository access to, even though this repository is private. " +
                                "If you're choosing plain text for command-line use, holderctl " +
                                "already handles encrypted cards automatically, so that's not " +
                                "necessary just for that.",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.error,
                            modifier = Modifier.padding(top = 8.dp),
                        )
                    }
                }
                else -> null
            },
        )
    }
}


/** How many of each project's most recently edited cards its tile names. */
private const val PROJECT_RECENT_TITLES = 3

/** Each project's most recently edited card titles. Blocking: call from Dispatchers.IO. A project
 * that can't be read is left out, so the rest still show theirs. */
private fun projectRecentTitles(projects: List<HolderProject>): Map<String, List<String>> =
    projects.mapNotNull { project ->
        runCatching {
            project.projectId to HolderNative.listCardsPage(
                project.projectId,
                order = ListCardsOrder.UPDATED_DESC,
                limit = PROJECT_RECENT_TITLES,
            ).items.filter { it.deletedAt == null }.map { it.title }
        }.getOrNull()
    }.toMap()

/** "What is a Project?" */
private val PROJECT_HELP = listOf(
    "A Holder Project is a collection of cards, like a card index box or a filing cabinet, " +
        "but because it's digital, you don't have to worry about running out of space.",
    "You start with one Project called Home. Don't rush to create more Projects before you " +
        "need them. Feel free to put everything in Home, whatever the subject. Holder has " +
        "powerful tools for tagging and organising your cards into hierarchies and groups.",
    "Projects are particularly useful when you want to control who can access and contribute " +
        "to your knowledge. You might end up with a personal Project just for yourself, another " +
        "shared with your family, and a third for a group of friends with a shared hobby.",
)

@Composable
private fun NewProjectButton(onClick: () -> Unit, modifier: Modifier = Modifier) {
    TextButton(onClick = onClick, modifier = modifier) {
        Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.padding(end = 8.dp))
        Text("New project")
    }
}
