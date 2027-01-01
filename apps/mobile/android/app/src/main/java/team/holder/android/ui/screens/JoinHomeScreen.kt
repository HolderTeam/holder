package team.holder.android.ui.screens

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.provider.Settings
import android.view.WindowManager
import androidx.activity.compose.LocalActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.SavedStateHandle
import androidx.lifecycle.viewModelScope
import androidx.lifecycle.viewmodel.compose.viewModel
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.GitHubBackfill
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.network.LocalNetworkAccess
import team.holder.android.shareText
import team.holder.android.sync.GitSyncScheduler
import team.holder.android.sync.JoinState
import team.holder.android.sync.joinMyHome
import team.holder.android.deviceName
import team.holder.android.sync.syncNow
import team.holder.android.ui.GitHubBackfillDialog
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.QrScanner
import team.holder.android.ui.githubCheckFailureReason
import team.holder.android.ui.githubErrorMessage
import team.holder.android.ui.openUrlExternally
import team.holder.android.ui.rememberLocalNetworkPermission

private const val KEPT_CODE = "code"
private const val SCANNED_AT = "scanned at"

/** Outlasts turning the phone: asking again with the same code would look like a second device. */
class JoinHomeViewModel(application: android.app.Application, saved: SavedStateHandle) : AndroidViewModel(application) {
    /** The screen's, which changes when the phone is turned. */
    internal var browser: GitHubConnectionCoordinator.GitHubBrowserLauncher? = null

    internal val flow = JoinHomeFlow(
        viewModelScope,
        read = HolderNative::readHomeCode,
        access = ::access,
        join = { code, scannedAt, wasAdded, report ->
            joinMyHome(code, deviceName(application), scannedAt, wasAdded = wasAdded, report = report)
        },
        ownHome = {
            HolderNative.listProjects().firstOrNull { it.isHome }?.let {
                OwnHome(HolderNative.listProjectActivity()[it.projectId]?.cardCount, !it.gitRemoteUrl.isNullOrBlank())
            }
        },
        key = GitIdentity::sshPublicKeyLine,
        keep = { code, scannedAt ->
            saved[KEPT_CODE] = code
            saved[SCANNED_AT] = scannedAt
        },
    )

    init {
        saved.get<String>(KEPT_CODE)?.let { flow.open(it, saved[SCANNED_AT] ?: 0) }
    }

    override fun onCleared() {
        // The rest needs no screen.
        val state = (flow.step.value as? JoinHomeStep.Joining)?.state
        if (state is JoinState.Fetching || state is JoinState.Switching || state is JoinState.TooLateToCancel) GitSyncScheduler.enqueueSoon(getApplication())
    }

    private suspend fun access(owner: String, repo: String, signIn: Boolean): HomeAccess {
        val context = getApplication<android.app.Application>()
        var status = GitHubConnection.status(context)
        if (signIn && status.isSignedOut) {
            val launcher = browser ?: return HomeAccess.SignedOut()
            var ended = false
            try {
                status = when (val connected = GitHubConnection.connect(context, launcher)) {
                    is GitHubResult.Success -> connected.value
                    is GitHubResult.Failure -> return HomeAccess.SignedOut(githubErrorMessage(connected.error))
                }
                ended = true
            } finally {
                if (!ended) withContext(NonCancellable) { GitHubConnection.cancelConnect() }
            }
        }
        if (status.isSignedOut) return HomeAccess.SignedOut()
        (status as? GitHubStatus.Unchecked)?.let {
            return HomeAccess.Refused(
                "Holder couldn't check your GitHub sign-in (${githubCheckFailureReason(it.reason)}). Try again once you're online.",
            )
        }
        val login = GitHubConnection.signedInLogin(context)
        val asks = object : HomeRepository {
            override suspend fun access() = GitHubConnection.repositoryAccess(context, owner, repo)
            override suspend fun isOrganisations() = GitHubConnection.isOrganisation(context, owner)
            override suspend fun others() = when (
                val all = if (login.equals(owner, ignoreCase = true)) {
                    GitHubConnection.contributors(context, owner, repo)
                } else {
                    GitHubConnection.everyoneWithAccess(context, owner, repo)
                }
            ) {
                is GitHubResult.Failure -> all
                is GitHubResult.Success ->
                    GitHubResult.Success(all.value.map { it.login }.filterNot { it.equals(login, ignoreCase = true) })
            }
        }
        val settings = (status as? GitHubStatus.Connected)?.installationSettingsUrl
        return homeAccess(owner, repo, login, asks, settings)
    }
}

private val GitHubStatus.isSignedOut: Boolean
    get() = this is GitHubStatus.NotConnected || this is GitHubStatus.AuthorizationRequired

/** "I already use Holder": this phone joins the Home of the person's computer by its code. */
@Composable
fun JoinHomeScreen(
    onBack: () -> Unit,
    onUseFile: () -> Unit,
    browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
) {
    val context = LocalContext.current
    val model = viewModel<JoinHomeViewModel>()
    DisposableEffect(browserLauncher) {
        model.browser = browserLauncher
        onDispose { if (model.browser === browserLauncher) model.browser = null }
    }
    val step by model.flow.step.collectAsState()
    val scope = rememberCoroutineScope()

    var refused by rememberSaveable { mutableStateOf(false) }
    val askForCamera = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { allowed ->
        refused = !allowed
        if (allowed) model.flow.scan()
    }

    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)
    val joined = (step as? JoinHomeStep.Joining)?.state is JoinState.Joined
    // The projects that were only on this phone, offered once.
    var toOffer by remember { mutableStateOf(emptyList<HolderProject>()) }
    LaunchedEffect(joined) {
        if (!joined) return@LaunchedEffect
        // Beside the sync: neither waits for the other, and both can be slow.
        launch { toOffer = GitHubBackfill.toOfferIfConnected(context) }
        val projects = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrDefault(emptyList())
        syncNow(projects, localNetwork)
    }
    if (toOffer.isNotEmpty()) {
        GitHubBackfillDialog(
            projects = toOffer,
            onFinished = {
                toOffer = emptyList()
                scope.launch { GitHubBackfill.markOffered(context) }
            },
        )
    }

    // The person looks from one screen to the other, and types on neither for a while.
    val view = LocalView.current
    val waiting = step is JoinHomeStep.Joining && !joined
    DisposableEffect(waiting) {
        view.keepScreenOn = waiting
        onDispose { view.keepScreenOn = false }
    }

    // The code and the number stay out of screenshots and the list of recent apps.
    val window = LocalActivity.current?.window
    DisposableEffect(window) {
        window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        onDispose { window?.clearFlags(WindowManager.LayoutParams.FLAG_SECURE) }
    }

    JoinHomeContent(
        step = step,
        hasCamera = remember(context) { context.packageManager.hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY) },
        cameraRefused = refused,
        onBack = onBack,
        onScan = {
            if (ContextCompat.checkSelfPermission(context, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
                refused = false
                model.flow.scan()
            } else {
                askForCamera.launch(Manifest.permission.CAMERA)
            }
        },
        onUseFile = onUseFile,
        onAppSettings = {
            context.startActivity(
                Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", context.packageName, null)),
            )
        },
        onItsMine = {
            val address = (step as? JoinHomeStep.IsItYours)?.home?.address
            scope.launch {
                // A server at home, which Android may keep apps away from.
                val blocked = address?.takeIf { parseGitHubOwnerRepo(it) == null }
                    ?.let { localNetwork.ensureAllowed(LocalNetworkAccess.hostOfGitRemote(it)) }
                if (blocked != null) model.flow.failed(blocked) else model.flow.itsMine()
            }
        },
        onMyOwnCode = model.flow::itsMyOwnCode,
        onItWasAdded = model.flow::itWasAdded,
        onSignIn = model.flow::signIn,
        onShareKey = { shareText(context, it, "Share This Phone's Key") },
        onKeyIsThere = model.flow::keyIsThere,
        onTryAgain = model.flow::tryAgain,
        onStartOver = model.flow::startOver,
        onGiveUp = model.flow::giveUp,
        onOpenUrl = { openUrlExternally(context, it) },
        camera = {
            QrScanner(
                onCode = model.flow::scanned,
                onFailed = { model.flow.failed("Holder couldn't use the camera: $it") },
                modifier = Modifier.fillMaxSize(),
            )
        },
    )
}

/** [camera] fills the space it's given. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun JoinHomeContent(
    step: JoinHomeStep,
    hasCamera: Boolean,
    cameraRefused: Boolean,
    onBack: () -> Unit,
    onScan: () -> Unit,
    onUseFile: () -> Unit,
    onAppSettings: () -> Unit,
    onItsMine: () -> Unit,
    onMyOwnCode: () -> Unit,
    onItWasAdded: () -> Unit,
    onSignIn: () -> Unit,
    onShareKey: (String) -> Unit,
    onKeyIsThere: () -> Unit,
    onTryAgain: () -> Unit,
    onStartOver: () -> Unit,
    onGiveUp: () -> Unit,
    onOpenUrl: (String) -> Unit,
    camera: @Composable () -> Unit,
) {
    BackHandler(enabled = step is JoinHomeStep.Scanning || step is JoinHomeStep.IsItYours || step is JoinHomeStep.NotOnlyYou || step is JoinHomeStep.AddKey, onBack = onStartOver)
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("I Already Use Holder") },
                navigationIcon = {
                    IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back") }
                },
            )
        },
    ) { innerPadding ->
        Column(
            modifier = Modifier.fillMaxWidth().padding(innerPadding).verticalScroll(rememberScrollState()).padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            when (step) {
                JoinHomeStep.Start -> {
                    Text("Your cards can come to this phone from your computer.")
                    if (hasCamera) {
                        Text("On your computer, open Holder's Preferences, choose Sync, then Add your phone. Then scan the code it shows. Never scan one that somebody else gives you.")
                        if (cameraRefused) {
                            Trouble("Holder may not use the camera. Allow it in Android's settings, or use a recovery file.")
                            TextButton(onClick = onAppSettings) { Text("Open Settings") }
                        }
                        Button(onClick = onScan) { Text("Scan the Code") }
                    }
                    TextButton(onClick = onUseFile) { Text("Use a recovery file instead") }
                }
                is JoinHomeStep.Scanning -> {
                    Text("Point the camera at the code on your computer.")
                    Box(
                        Modifier.widthIn(max = 480.dp).fillMaxWidth().aspectRatio(1f).clip(RoundedCornerShape(12.dp))
                            .semantics { contentDescription = "What the camera sees" },
                    ) { camera() }
                    step.hint?.let { Trouble(it) }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.IsItYours -> {
                    Title("Does your computer show the same?")
                    step.home.computer?.let { Fact("Computer", it) }
                    step.home.account?.let { Fact("GitHub account", it) } ?: Fact("Server", step.home.server)
                    step.home.homeCode?.let { Fact("Home", it) }
                    Text("Look under the QR code on your computer. If it's somebody else's computer, or they sent you the code, stop here.")
                    Text(whatYouShare(step.cards, step.ownSyncs))
                    Button(onClick = onItsMine) { Text("Yes, It's the Same") }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.SignIn -> {
                    Title("Sign in to GitHub")
                    Text("Your Home is in ${step.owner}'s account, so sign in as ${step.owner}.")
                    step.error?.let { Trouble(it) }
                    Button(onClick = onSignIn) { Text("Sign in to GitHub") }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.Checking -> {
                    Busy(step.what)
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.NotAllowed -> {
                    Trouble(step.reason)
                    step.url?.let { url -> Button(onClick = { onOpenUrl(url) }) { Text("Open GitHub") } }
                    TextButton(onClick = onTryAgain) { Text("Try Again") }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.NotOnlyYou -> {
                    Title("Is this code from your own computer?")
                    Text("${named(step.others)} can use ${step.repository} on GitHub too.")
                    Text("If somebody else gave you the code, stop here. Your cards and the keys of your projects would go to them.")
                    Button(onClick = onMyOwnCode) { Text("Yes, It's From My Computer") }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                }
                is JoinHomeStep.AddKey -> {
                    Title("Add this phone's key to your account on ${step.server}")
                    if (step.tried) Trouble("That didn't work yet. ${step.reason}") else Text(step.reason)
                    Text("Open your server's settings and look for SSH keys. It has to be the account your Home is in. You only do this once for each server.")
                    PublicKey(step.key)
                    TextButton(onClick = { onShareKey(step.key) }) { Text("Share Key") }
                    Button(onClick = onKeyIsThere) { Text("I've Added It") }
                    TextButton(onClick = onStartOver) { Text("Cancel") }
                    Text(
                        "If the code runs out meanwhile, make a new one on your computer and scan that.",
                        style = MaterialTheme.typography.bodySmall,
                    )
                }
                is JoinHomeStep.Joining -> Joining(step.state, onBack, onScan, onStartOver, onGiveUp, onItWasAdded)
                is JoinHomeStep.Stopped -> {
                    Trouble(step.reason)
                    if (hasCamera) Button(onClick = onScan) { Text("Scan Again") }
                    TextButton(onClick = onUseFile) { Text("Use a recovery file instead") }
                }
            }
        }
    }
}

@Composable
private fun ColumnScope.Joining(
    state: JoinState,
    onDone: () -> Unit,
    onScan: () -> Unit,
    onCancel: () -> Unit,
    onGiveUp: () -> Unit,
    onItWasAdded: () -> Unit,
) {
    when (state) {
        is JoinState.Asking, is JoinState.Waiting -> {
            Busy("Waiting for your computer…")
            StillTrying((state as? JoinState.Asking)?.trouble ?: (state as? JoinState.Waiting)?.trouble)
            TextButton(onClick = onCancel) { Text("Cancel") }
        }
        is JoinState.ShowNumber -> {
            Title("Type this number on your computer")
            Text(
                state.number.chunked(3).joinToString(" "),
                style = MaterialTheme.typography.displayMedium,
                fontFamily = FontFamily.Monospace,
                // Read as digits, not as a hundred thousand.
                modifier = Modifier.semantics { contentDescription = state.number.toList().joinToString(" ") },
            )
            StillTrying(state.trouble)
            TextButton(onClick = onCancel) { Text("Cancel") }
        }
        JoinState.WasItAdded -> {
            Title("Does your computer say that this phone can open your Home now?")
            Text("If it doesn't, somebody else's code brought you here. Cancel, and nothing on this phone goes anywhere.")
            Button(onClick = onItWasAdded) { Text("Yes, It Does") }
            TextButton(onClick = onCancel) { Text("Cancel") }
        }
        is JoinState.Fetching -> {
            Busy("Your computer said yes. Getting your cards…")
            StillTrying(state.trouble)
            Text("You can leave this screen. Holder finishes by itself.", style = MaterialTheme.typography.bodySmall)
            TextButton(onClick = onGiveUp) { Text("Cancel") }
        }
        is JoinState.Switching -> {
            Busy("Your cards are here. Finishing…")
            StillTrying(state.trouble)
            if (state.trouble != null) TextButton(onClick = onGiveUp) { Text("Cancel") }
        }
        JoinState.Stopping -> Busy("Stopping…")
        JoinState.Joined -> {
            Title("Your Home is here")
            Text("Your other projects are on their way.")
            Button(onClick = onDone) { Text("Done") }
        }
        JoinState.TooLate -> {
            Trouble("The code has run out. Make a new one on your computer.")
            Button(onClick = onScan) { Text("Scan Again") }
        }
        is JoinState.NotRemoved -> {
            Trouble("That Home couldn't be removed again: ${state.reason}")
            Text("Delete it in your list of projects, or Holder may still finish joining it.")
            Button(onClick = onDone) { Text("Done") }
        }
        JoinState.TooLateToCancel -> {
            Text("It's too late to cancel. The other devices that share this phone's Home may already know that it moves.")
            Text("Nothing is lost. Holder finishes the move by itself as soon as it can reach both Homes.")
            Button(onClick = onDone) { Text("Done") }
        }
        // The step before this one shows it.
        is JoinState.NotLetIn -> Trouble(state.reason)
        is JoinState.Failed -> {
            Trouble("This phone couldn't join your Home: ${state.reason}")
            Button(onClick = onScan) { Text("Scan Again") }
        }
    }
}

/** An organisation can have hundreds. */
internal fun named(people: List<String>): String {
    val shown = if (people.size > 6) people.take(5) + "${people.size - 5} others" else people
    return if (shown.size < 2) shown.joinToString() else shown.dropLast(1).joinToString() + " and " + shown.last()
}

/** The welcome card is one that Holder made. */
internal fun whatYouShare(cards: Int?, syncs: Boolean = false): String {
    val what = when {
        cards == null -> "The cards in Home on this phone move to the Home on your computer"
        cards <= 1 -> "Anything in Home on this phone moves to the Home on your computer"
        else -> "The $cards cards in Home on this phone move to the Home on your computer"
    }
    val others = if (syncs) " If other devices share this phone's Home, they move there too when they next sync." else ""
    return "$what, and your computer gets the keys of all your projects here.$others"
}

@Composable
private fun Fact(name: String, value: String) =
    Column(Modifier.semantics(mergeDescendants = true) {}) {
        Text(name, style = MaterialTheme.typography.labelMedium)
        Text(value, style = MaterialTheme.typography.titleMedium)
    }

@Composable
private fun Title(text: String) =
    Text(text, style = MaterialTheme.typography.titleMedium, modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite })

@Composable
private fun Trouble(text: String) =
    Text(text, color = MaterialTheme.colorScheme.error, modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite })

@Composable
private fun StillTrying(trouble: String?) {
    if (trouble != null) Text("Still trying: $trouble", style = MaterialTheme.typography.bodySmall)
}

@Composable
private fun Busy(what: String) {
    CircularProgressIndicator()
    Text(what, modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite })
}
