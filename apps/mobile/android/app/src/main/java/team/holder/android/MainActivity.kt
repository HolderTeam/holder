package team.holder.android

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Parcelable
import android.provider.OpenableColumns
import android.util.Log
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.browser.auth.AuthTabIntent
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.mapSaver
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.core.os.BundleCompat
import androidx.lifecycle.lifecycleScope
import androidx.navigation.NavType
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.currentBackStackEntryAsState
import androidx.navigation.compose.rememberNavController
import androidx.navigation.navArgument
import java.io.File
import java.net.URLDecoder
import java.net.URLEncoder
import java.time.LocalDate
import java.time.ZoneId
import java.util.UUID
import java.util.concurrent.atomic.AtomicLong
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.diagnostics.ACTION_OPEN_DIAGNOSTICS
import team.holder.android.editor.CardText
import team.holder.android.editor.CardTextSaver
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.editor.StoredCard
import team.holder.android.editor.HolderCardWriter
import team.holder.android.editor.RecoveryReplay
import team.holder.android.git.backup.RestoreOffer
import team.holder.android.git.backup.SnapshotProtection
import team.holder.android.git.backup.SnapshotScheduler
import team.holder.android.git.backup.snapshotFile
import team.holder.android.git.github.GitHubActivityBrowserLauncher
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubConnectionCoordinator
import team.holder.android.home
import team.holder.android.language.TranslationModels
import team.holder.android.resource.AttachmentTranslationNeeds
import team.holder.android.resource.attachPickedFile
import team.holder.android.resource.attachProblem
import team.holder.android.sync.ACTION_OPEN_PROJECT_CONTRIBUTORS
import team.holder.android.sync.EXTRA_PROJECT_ID
import team.holder.android.sync.GitSyncScheduler
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.ProjectPickerDialog
import team.holder.android.ui.screens.JoinHomeScreen
import team.holder.android.ui.screens.AboutSettingsScreen
import team.holder.android.ui.screens.AddConnectionScreen
import team.holder.android.ui.screens.AddMilestoneScreen
import team.holder.android.ui.screens.AppearanceSettingsScreen
import team.holder.android.ui.screens.BackupSettingsScreen
import team.holder.android.ui.screens.CalendarScreen
import team.holder.android.ui.screens.CardEditScreen
import team.holder.android.ui.screens.CardHistoryScreen
import team.holder.android.ui.screens.CardListScreen
import team.holder.android.ui.screens.CardViewPagerScreen
import team.holder.android.ui.screens.CardViewScreen
import team.holder.android.ui.screens.ConflictCompareScreen
import team.holder.android.ui.screens.ConflictListScreen
import team.holder.android.ui.screens.ConnectionsScreen
import team.holder.android.ui.screens.ContributorsScreen
import team.holder.android.ui.screens.DevelopersSettingsScreen
import team.holder.android.ui.screens.DiagnosticsSettingsScreen
import team.holder.android.ui.screens.EditorSaveScope
import team.holder.android.ui.screens.EditorSettingsScreen
import team.holder.android.ui.screens.GitSyncScreen
import team.holder.android.ui.screens.LanguagesSettingsScreen
import team.holder.android.ui.screens.OnDeviceMlKitPrompt
import team.holder.android.ui.screens.PrivacySettingsScreen
import team.holder.android.ui.screens.ProjectListScreen
import team.holder.android.ui.screens.ProjectRecoveryKeyScreen
import team.holder.android.ui.screens.ProjectSettingsScreen
import team.holder.android.ui.screens.RecoverProjectScreen
import team.holder.android.ui.screens.RemoteRepositoryScreen
import team.holder.android.ui.screens.ResourcesScreen
import team.holder.android.ui.screens.RestoreBackupScreen
import team.holder.android.ui.screens.SearchScreen
import team.holder.android.ui.screens.SetUpSyncScreen
import team.holder.android.ui.screens.SettingsScreen
import team.holder.android.ui.screens.ShareProjectScreen
import team.holder.android.ui.screens.StartScreen
import team.holder.android.ui.screens.StorageSettingsScreen
import team.holder.android.ui.screens.SyncSettingsScreen
import team.holder.android.ui.screens.TagResultsScreen
import team.holder.android.ui.screens.ToolsScreen
import team.holder.android.ui.screens.TranslationLanguagesScreen
import team.holder.android.ui.screens.TrashScreen
import team.holder.android.ui.screens.editWithAttachmentText
import team.holder.android.ui.screens.rememberProjectLoad
import team.holder.android.ui.screens.YourDevicesScreen
import team.holder.android.ui.theme.HolderTheme

private const val KEY_AUTH_TAB_OUTSTANDING_ATTEMPT_ID = "authTabOutstandingAttemptId"
private const val KEY_PENDING_RECOVERY_TOKEN = "pendingRecoveryToken"
private const val KEY_PENDING_SHARED_TEXT = "pendingSharedText"
private const val KEY_PENDING_SHARED_FILES = "pendingSharedFiles"
private const val KEY_PENDING_NEW_CARD_SHORTCUT = "pendingNewCardShortcut"
private const val KEY_PENDING_OPEN_DIAGNOSTICS = "pendingOpenDiagnostics"
private const val KEY_PENDING_OPEN_CONTRIBUTORS = "pendingOpenContributors"

/** What another app's Share action handed off (see the SEND/SEND_MULTIPLE intent-filters in
 * AndroidManifest.xml), read by [MainActivity.sharedContentFromIntent]. Kept as two cases
 * rather than a single "text or uris" shape so a future ACTION_PROCESS_TEXT branch (selected
 * text -> "Holder" in the text-selection toolbar) can fold into [Text] without a third case. */
sealed class PendingSharedContent {
    /** Sets each share apart from any other, even one with the same contents, so sharing the
     * same link twice is two shares: Compose state and effects compare shares by equality. */
    abstract val id: Long

    data class Text(val text: String, override val id: Long = nextShareId()) : PendingSharedContent()
    data class Files(val uris: List<Uri>, override val id: Long = nextShareId()) : PendingSharedContent()
}

private val shareIds = AtomicLong()

private fun nextShareId(): Long = shareIds.incrementAndGet()

private sealed interface StoreState {
    data object Opening : StoreState
    data object Ready : StoreState
    data class Failed(val error: Throwable) : StoreState
}

/** Shown while the native store opens. Blank for the first moment, so an ordinary fast start
 * doesn't flash a message; says what's happening once it's clearly taking a while (a database
 * rebuild on a slow phone). */
@Composable
private fun OpeningStore() {
    var slow by remember { mutableStateOf(false) }
    LaunchedEffect(Unit) {
        delay(400)
        slow = true
    }
    Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
        if (slow) {
            CenteredMessage(Modifier.padding(innerPadding)) {
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    CircularProgressIndicator()
                    Text("Opening Holder…", modifier = Modifier.padding(top = 16.dp))
                }
            }
        }
    }
}

class MainActivity : ComponentActivity() {
    // Set from a .holder file opened directly (Files app, email attachment, etc. -- see
    // OpenFileActivity) rather than a token pasted by hand.
    // A regular property with Compose's `by` delegate, not composable state: it needs to be
    // writable from onNewIntent, which runs outside the setContent{} composition entirely.
    private var pendingRecoveryToken by mutableStateOf<String?>(null)

    // Set from another app's Share action (see the SEND/SEND_MULTIPLE intent-filters in
    // AndroidManifest.xml) -- mirrors pendingRecoveryToken exactly, same onCreate/onNewIntent
    // shape, same reason it's a plain mutableStateOf field rather than composable state.
    private var pendingSharedContent by mutableStateOf<PendingSharedContent?>(null)

    // Set once saving the pending share has started. A plain field, so setting it doesn't
    // restart the effect doing the save; onSaveInstanceState leaves a taken share out, so a
    // rotation mid-save can't save it twice.
    private var sharedContentTaken = false

    // Set from the "New card" static app shortcut (see res/xml/shortcuts.xml) -- same
    // onCreate/onNewIntent shape as pendingRecoveryToken/pendingSharedContent above, but a
    // plain Boolean rather than a payload type since the shortcut carries no data of its own.
    private var pendingNewCardShortcut by mutableStateOf(false)

    // Set when opened via a background-reliability notification's tap target (see
    // team.holder.android.diagnostics.ReliabilityNotifier) -- same onCreate/onNewIntent shape as
    // pendingNewCardShortcut above.
    private var pendingOpenDiagnostics by mutableStateOf(false)

    // The project whose Contributors page a device notification opens (see LostDeviceCheck).
    private var pendingOpenContributors by mutableStateOf<String?>(null)

    // Whether HolderNative.initialize has finished, set from onCreate's background open.
    private var storeState by mutableStateOf<StoreState>(StoreState.Opening)

    // A non-secret SavedState mirror of the coordinator-owned unresolved Auth Tab marker. It
    // survives process death only so a restored stale result is discarded and a fresh Auth Tab
    // is not launched through the same registration first; it is never OAuth authority. A
    // plain field, not Compose state -- restored/saved at the ActivityResult lifecycle edge.
    @Volatile
    private var authTabOutstandingAttemptId: String? = null

    // Registered unconditionally, as a field initializer -- must happen before this Activity
    // reaches STARTED, and must never be created conditionally inside a Composable (see
    // GitHubActivityBrowserLauncher's doc comment for why: "at most one unresolved AuthTabIntent
    // launch per registration, ever" is the policy GitHubConnectionCoordinator's own design
    // relies on to disambiguate a late result).
    private val authTabLauncher = AuthTabIntent.registerActivityResultLauncher(this) { result ->
        GitHubConnection.handleAuthTabResult(result) {
            authTabOutstandingAttemptId = null
        }
    }

    private val githubBrowserLauncher = GitHubActivityBrowserLauncher(
        authTabLauncher = authTabLauncher,
        setOutstandingAttemptId = { attemptId ->
            authTabOutstandingAttemptId = attemptId?.toString()
        },
    )

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // Holder's icon should return to whatever was open. When Holder was first started some
        // other way, such as by opening a project's file, Android puts a second copy on top
        // instead, hiding GitHub's sign-in page. Close it, which shows what was open.
        if (!isTaskRoot && intent.action == Intent.ACTION_MAIN && intent.hasCategory(Intent.CATEGORY_LAUNCHER)) {
            finish()
            return
        }
        authTabOutstandingAttemptId = savedInstanceState?.getString(KEY_AUTH_TAB_OUTSTANDING_ATTEMPT_ID)
        GitHubConnection.restoreAuthTabOutstandingAttemptId(
            authTabOutstandingAttemptId?.let { runCatching { UUID.fromString(it) }.getOrNull() },
        )
        if (savedInstanceState == null) {
            takeOpenedFile(intent)
            pendingSharedContent = sharedContentFromIntent(intent)
            pendingNewCardShortcut = isNewCardShortcutIntent(intent)
            pendingOpenDiagnostics = isOpenDiagnosticsIntent(intent)
            pendingOpenContributors = openContributorsIntentProject(intent)
        } else {
            // Rebuilt after a rotation or a restart: the intent that opened this activity was
            // handled already, so only what was still waiting carries over.
            restorePending(savedInstanceState)
        }
        lifecycleScope.launch(Dispatchers.IO) {
            pruneShares(File(cacheDir, "shared-files"), System.currentTimeMillis())
            try {
                TranslationModels.resumeDownloads(applicationContext)
                AttachmentTranslationNeeds.resume(applicationContext)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // The next start, download or Primary language change tries again.
            }
        }

        // Captured before initialize() below, which creates this directory if it's missing --
        // its absence right now is the exact, one-shot signal that this is the first launch
        // this install has ever done. See SnapshotProtection's doc comment for why that matters.
        val holderDataDir = File(filesDir, "holder")
        val dataDirExistedBeforeInit = holderDataDir.exists()

        // Opening the native store can take seconds (the first open rebuilds the database
        // from the project files when it's missing or stale), so it runs off the main thread
        // (issue #105) and the screen says "Opening Holder…" meanwhile. NonCancellable: if
        // this activity is recreated mid-open, initialize still finishes, and the snapshot
        // marker below is still set exactly once, on the launch that found the data dir
        // missing. Already open (recreation, or a worker opened it first): no wait shown.
        if (HolderNative.isInitialized) storeState = StoreState.Ready
        lifecycleScope.launch {
            val error = withContext(NonCancellable + Dispatchers.IO) {
                runCatching {
                    HolderNative.initialize(
                        context = this@MainActivity,
                        dataDir = holderDataDir,
                        schemaSql = assets.open("schema.sql").bufferedReader().use { it.readText() },
                    )
                    // Only meaningful right after a successful initialize -- a failed one never
                    // gets far enough to seed the fresh "Home" project SnapshotProtection is
                    // guarding against. Must come before SnapshotScheduler.reconcile below.
                    SnapshotProtection.armIfFreshInstallHasAnUnseenSnapshot(
                        filesDir, snapshotFile(this@MainActivity), dataDirExistedBeforeInit,
                    )
                }.exceptionOrNull()
            }
            storeState = error?.let { StoreState.Failed(it) } ?: StoreState.Ready
            // Always on, no settings to read first -- see SnapshotScheduler's doc comment for
            // why this doesn't need the enabled/interval dance GitSyncScheduler's call does.
            SnapshotScheduler.reconcile(applicationContext)
        }

        // Restores the background-sync schedule on every process start: a fresh process has
        // no memory of a periodic work request enqueued in a past one, only what WorkManager
        // itself persisted -- re-deriving it from settings here keeps the two in sync even if
        // e.g. the app was reinstalled or the setting changed while the process was dead.
        lifecycleScope.launch {
            val enabled = HolderSettings.gitBackgroundSyncEnabled(applicationContext).first()
            val intervalMinutes = HolderSettings.gitBackgroundSyncIntervalMinutes(applicationContext).first()
            GitSyncScheduler.reconcile(applicationContext, enabled, intervalMinutes)
        }
        // Sync soon after each change, as well as on the interval above.
        HolderNative.onLocalChange = { GitSyncScheduler.syncAfterChange(applicationContext) }

        enableEdgeToEdge()
        setContent {
            HolderTheme {
                if (storeState == StoreState.Ready) OnDeviceMlKitPrompt()
                when (val state = storeState) {
                    StoreState.Opening -> OpeningStore()
                    is StoreState.Failed -> Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                        CenteredMessage(Modifier.padding(innerPadding)) {
                            Text("Failed to open Holder store: ${state.error.message ?: state.error::class.java.simpleName}")
                        }
                    }
                    StoreState.Ready -> HolderNavHost(
                        coldStart = savedInstanceState == null,
                        pendingRecoveryToken = pendingRecoveryToken,
                        onRecoveryTokenHandled = { pendingRecoveryToken = null },
                        pendingSharedContent = pendingSharedContent,
                        // Each acts only on the share it names (compared by identity): a newer share
                        // that arrived meanwhile stays waiting.
                        onSharedContentTaken = { shared -> if (pendingSharedContent === shared) sharedContentTaken = true },
                        onSharedContentHandled = { shared ->
                            if (pendingSharedContent === shared) {
                                pendingSharedContent = null
                                sharedContentTaken = false
                            }
                        },
                        pendingNewCardShortcut = pendingNewCardShortcut,
                        onNewCardShortcutHandled = { pendingNewCardShortcut = false },
                        pendingOpenDiagnostics = pendingOpenDiagnostics,
                        onOpenDiagnosticsHandled = { pendingOpenDiagnostics = false },
                        pendingOpenContributors = pendingOpenContributors,
                        onOpenContributorsHandled = { pendingOpenContributors = null },
                        githubBrowserLauncher = githubBrowserLauncher,
                    )
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        // Opening Holder (or coming back to it) brings in what other devices changed, and keeps
        // doing so while it's open.
        GitSyncScheduler.foregroundStarted(this)
    }

    override fun onStop() {
        super.onStop()
        // A rotation stops and starts the activity at once: it carries on as if nothing happened.
        if (!isChangingConfigurations) GitSyncScheduler.foregroundStopped(this)
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putString(KEY_AUTH_TAB_OUTSTANDING_ATTEMPT_ID, authTabOutstandingAttemptId)
        outState.putString(KEY_PENDING_RECOVERY_TOKEN, pendingRecoveryToken)
        when (val shared = pendingSharedContent.takeUnless { sharedContentTaken }) {
            is PendingSharedContent.Text -> outState.putString(KEY_PENDING_SHARED_TEXT, shared.text)
            is PendingSharedContent.Files -> outState.putParcelableArrayList(KEY_PENDING_SHARED_FILES, ArrayList(shared.uris))
            null -> {}
        }
        outState.putBoolean(KEY_PENDING_NEW_CARD_SHORTCUT, pendingNewCardShortcut)
        outState.putBoolean(KEY_PENDING_OPEN_DIAGNOSTICS, pendingOpenDiagnostics)
        outState.putString(KEY_PENDING_OPEN_CONTRIBUTORS, pendingOpenContributors)
    }

    /** Brings back what [onSaveInstanceState] kept that the app hadn't got to yet: an opened
     * file, a share or a shortcut still waiting. */
    private fun restorePending(state: Bundle) {
        pendingRecoveryToken = state.getString(KEY_PENDING_RECOVERY_TOKEN)
        pendingSharedContent = state.getString(KEY_PENDING_SHARED_TEXT)?.let { PendingSharedContent.Text(it) }
            ?: BundleCompat.getParcelableArrayList(state, KEY_PENDING_SHARED_FILES, Uri::class.java)
                ?.let { PendingSharedContent.Files(it) }
        pendingNewCardShortcut = state.getBoolean(KEY_PENDING_NEW_CARD_SHORTCUT)
        pendingOpenDiagnostics = state.getBoolean(KEY_PENDING_OPEN_DIAGNOSTICS)
        pendingOpenContributors = state.getString(KEY_PENDING_OPEN_CONTRIBUTORS)
    }

    // Fires when a .holder file is opened while this activity is already running (OpenFileActivity
    // starts it in Holder's own task, and launchMode "singleTop" routes it here).
    // GitHub App Link returns have their own narrow exported GitHubCallbackActivity.
    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        takeOpenedFile(intent)
        sharedContentFromIntent(intent)?.let {
            pendingSharedContent = it
            sharedContentTaken = false
        }
        if (isNewCardShortcutIntent(intent)) pendingNewCardShortcut = true
        if (isOpenDiagnosticsIntent(intent)) pendingOpenDiagnostics = true
        openContributorsIntentProject(intent)?.let { pendingOpenContributors = it }
    }

    /** Sorts a file this activity was opened on (see [OpenedFile]), and says so when it isn't a project's
     * file. Does nothing for any other launch. */
    private fun takeOpenedFile(intent: Intent?) {
        val text = openedFileText(intent) ?: return
        fun tell(message: String) = Toast.makeText(this, message, Toast.LENGTH_LONG).show()
        when (val opened = OpenedFile.of(text)) {
            is OpenedFile.RecoveryKey -> pendingRecoveryToken = opened.text
            is OpenedFile.Refused -> tell(opened.reason)
            OpenedFile.NotAMessage -> tell("This file isn't one Holder opens.")
        }
    }

    /** A .holder file's text, read by [OpenFileActivity] from a file app or an email
     * attachment. Null for any other launch (the normal case: tapping the launcher icon). */
    private fun openedFileText(intent: Intent?): String? {
        if (intent?.action != OpenFileActivity.ACTION_OPEN_FILE_TEXT) return null
        return intent.getStringExtra(OpenFileActivity.EXTRA_FILE_TEXT)?.takeIf { it.isNotBlank() }
    }

    /** True when this activity was opened via the "New card" static app shortcut (see
     * res/xml/shortcuts.xml and the intent's own targetClass/no-targetPackage comment there). */
    private fun isNewCardShortcutIntent(intent: Intent?): Boolean =
        intent?.action == "team.holder.android.action.NEW_CARD"

    /** True when this activity was opened via a background-reliability notification's tap
     * target (see [team.holder.android.diagnostics.ReliabilityNotifier]). */
    /** The project to open the Contributors page of, when opened from a device notification. */
    private fun openContributorsIntentProject(intent: Intent?): String? =
        intent?.takeIf { it.action == ACTION_OPEN_PROJECT_CONTRIBUTORS }?.getStringExtra(EXTRA_PROJECT_ID)

    private fun isOpenDiagnosticsIntent(intent: Intent?): Boolean =
        intent?.action == ACTION_OPEN_DIAGNOSTICS

    /** Reads what another app's Share action sent (Files app "Share" on a photo/PDF, a
     * browser's "Share" on a page URL, etc. -- see the SEND/SEND_MULTIPLE intent-filters in
     * AndroidManifest.xml). Null for any other launch, including a malformed share intent
     * missing the extra it should have -- never a fatal error, just nothing to share in.
     * A `when (intent?.action)` on purpose: `process_text.md`'s planned ACTION_PROCESS_TEXT
     * branch (reading EXTRA_PROCESS_TEXT into the same PendingSharedContent.Text case) slots
     * in here as a third arm. */
    private fun sharedContentFromIntent(intent: Intent?): PendingSharedContent? = runCatching {
        when (intent?.action) {
            Intent.ACTION_SEND -> {
                // A text file comes from Files as text/plain with the file itself and no text.
                val text = intent.getStringExtra(Intent.EXTRA_TEXT)?.takeIf { it.isNotBlank() }
                if (intent.type == "text/plain" && text != null) {
                    PendingSharedContent.Text(text)
                } else {
                    intentParcelableExtra(intent, Intent.EXTRA_STREAM, Uri::class.java)
                        ?.let { PendingSharedContent.Files(listOfNotNull(it)) }
                }
            }
            Intent.ACTION_SEND_MULTIPLE -> {
                intentParcelableArrayListExtra(intent, Intent.EXTRA_STREAM, Uri::class.java)
                    ?.takeIf { it.isNotEmpty() }
                    ?.let { PendingSharedContent.Files(it) }
            }
            Intent.ACTION_PROCESS_TEXT -> {
                intent.getCharSequenceExtra(Intent.EXTRA_PROCESS_TEXT)
                    ?.toString()
                    ?.takeIf { it.isNotBlank() }
                    ?.let { PendingSharedContent.Text(it) }
            }
            else -> null
        }
    }.getOrNull()
}

/** [Intent.getParcelableExtra] across the API 33 split -- the typed overload only exists from
 * API 33 on, so anything older falls back to the deprecated untyped one. */
@Suppress("DEPRECATION")
private fun <T> intentParcelableExtra(intent: Intent, name: String, clazz: Class<T>): T? =
    if (Build.VERSION.SDK_INT >= 33) {
        intent.getParcelableExtra(name, clazz)
    } else {
        val raw: Parcelable? = intent.getParcelableExtra(name)
        @Suppress("UNCHECKED_CAST")
        raw as? T
    }

/** [Intent.getParcelableArrayListExtra] across the same API 33 split as [intentParcelableExtra]. */
@Suppress("DEPRECATION")
private fun <T> intentParcelableArrayListExtra(intent: Intent, name: String, clazz: Class<T>): List<T>? =
    if (Build.VERSION.SDK_INT >= 33) {
        intent.getParcelableArrayListExtra(name, clazz)
    } else {
        val raw: ArrayList<Parcelable>? = intent.getParcelableArrayListExtra(name)
        @Suppress("UNCHECKED_CAST")
        raw as? List<T>
    }

/** Finishes saving a share after the window that started it is gone (see handleSharedContent). */
private object ShareSaveScope : CoroutineScope by CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)

/** A card made from a share. [problems] says, for each file that couldn't be attached, why. */
private data class SavedShare(val cardId: String, val title: String, val problems: List<String> = emptyList())

/** Text files up to this size become the card's content; bigger ones are attached. */
private const val SHARED_TEXT_FILE_LIMIT = 1024 * 1024

/** A shared file's text when it's a text file small enough to be a card's content, else null. */
private fun sharedTextFile(context: Context, uri: Uri): String? = runCatching {
    if (context.contentResolver.getType(uri)?.startsWith("text/") != true) return@runCatching null
    context.contentResolver.openInputStream(uri)?.use { input ->
        val out = java.io.ByteArrayOutputStream()
        val buffer = ByteArray(8192)
        while (out.size() <= SHARED_TEXT_FILE_LIMIT) {
            val read = input.read(buffer)
            if (read < 0) break
            out.write(buffer, 0, read)
        }
        if (out.size() > SHARED_TEXT_FILE_LIMIT) null else out.toString(Charsets.UTF_8.name())
    }
}.getOrNull()

/** Creates a card in [projectId] from [shared]: text as its content, a small text file's text,
 * or files as attachments. Null when the card couldn't be created. */
private suspend fun saveSharedContent(context: Context, shared: PendingSharedContent, projectId: String): SavedShare? {
    return when (shared) {
        is PendingSharedContent.Text -> runCatching {
            withContext(Dispatchers.IO) {
                HolderNative.createCard(projectId, titleFromFirstLine(shared.text), shared.text)
            }
        }.getOrNull()?.let { SavedShare(it.cardId, it.title) }
        is PendingSharedContent.Files -> {
            val first = shared.uris.firstOrNull()
            val title = first?.let { queryDisplayName(context, it) } ?: "Shared file"
            val text = shared.uris.singleOrNull()?.let { withContext(Dispatchers.IO) { sharedTextFile(context, it) } }
            if (text != null) {
                return runCatching { withContext(Dispatchers.IO) { HolderNative.createCard(projectId, title, text) } }
                    .getOrNull()?.let { SavedShare(it.cardId, title) }
            }
            val card = if (first == null) {
                null
            } else {
                runCatching { HolderCardWriter.create(projectId, title, "", null) }.getOrNull()
            }
            val problems = mutableListOf<String>()
            if (card != null) {
                // Sequential, not parallel -- attachPickedFile does its own file copy + native
                // import per URI, and updateCard below needs every reference collected first.
                val references = shared.uris.mapNotNull { fileUri ->
                    runCatching { attachPickedFile(context, projectId, card.cardId, fileUri) }
                        .onFailure { problems += attachProblem(queryDisplayName(context, fileUri) ?: "a file", it) }
                        .getOrNull()
                }
                if (references.isNotEmpty()) {
                    runCatching {
                        CardTextSaver(HolderCardWriter, projectId, card.cardId, card.revision)
                            .save(CardText(title, references.joinToString("\n")), baseContent = null)
                    }
                }
            }
            card?.let { SavedShare(it.cardId, title, problems) }
        }
    }
}

/** Same technique as AssetAttachment.kt's own private queryDisplayName (used by
 * [attachPickedFile]) -- duplicated here rather than exposed there for this one extra caller. */
private fun queryDisplayName(context: Context, uri: Uri): String? {
    val projection = arrayOf(OpenableColumns.DISPLAY_NAME)
    return context.contentResolver.query(uri, projection, null, null, null)?.use { cursor ->
        val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
        if (index >= 0 && cursor.moveToFirst()) cursor.getString(index) else null
    }
}

@Composable
private fun HolderNavHost(
    // False when Android recreated the activity from saved state: the back stack and any open
    // editor's text come back on their own then, so there's nothing to replay or reopen.
    coldStart: Boolean = true,
    pendingRecoveryToken: String? = null,
    onRecoveryTokenHandled: () -> Unit = {},
    pendingSharedContent: PendingSharedContent? = null,
    onSharedContentTaken: (PendingSharedContent) -> Unit = {},
    onSharedContentHandled: (PendingSharedContent) -> Unit = {},
    pendingNewCardShortcut: Boolean = false,
    onNewCardShortcutHandled: () -> Unit = {},
    pendingOpenDiagnostics: Boolean = false,
    onOpenDiagnosticsHandled: () -> Unit = {},
    pendingOpenContributors: String? = null,
    onOpenContributorsHandled: () -> Unit = {},
    githubBrowserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher,
) {
    val navController = rememberNavController()
    val scope = rememberCoroutineScope()
    val context = LocalContext.current
    val shownEntry by navController.currentBackStackEntryAsState()
    val shownProjectId = shownEntry?.arguments?.getString("projectId")
    DisposableEffect(shownProjectId) {
        GitSyncScheduler.shownProjectId = shownProjectId
        onDispose { GitSyncScheduler.shownProjectId = null }
    }
    // Read as the app opens, before the effects below handle and clear what's pending.
    val launchedWithRecoveryKey = remember { pendingRecoveryToken != null }
    val launchedWithSomewhereToGo = remember {
        pendingRecoveryToken != null || pendingSharedContent != null ||
            pendingNewCardShortcut || pendingOpenDiagnostics || pendingOpenContributors != null
    }

    // rememberSaveable: these back the app-bar titles on CardListScreen/CardViewScreen, which
    // otherwise fall back to a generic label ("Cards"/"Card") until the next navigation if the
    // process is recreated. selectedCardText doesn't need this: it only ever seeds
    // CardEditScreen's initial state, and that screen's own fields already restore themselves.
    var selectedProjectName by rememberSaveable { mutableStateOf("") }
    var selectedCardTitle by rememberSaveable { mutableStateOf("") }
    var selectedCardText by remember { mutableStateOf<StoredCard?>(null) }
    // Set alongside selectedCardTitle/selectedCardContent by the same onEdit callback below,
    // right before navigating from the reader into the edit route. Other entry points clear it.
    var pendingEditCursorOffset by remember { mutableStateOf<Int?>(null) }
    var cardListRefreshKey by remember { mutableIntStateOf(0) }
    var cardViewRefreshKey by remember { mutableIntStateOf(0) }
    var connectionsRefreshKey by remember { mutableIntStateOf(0) }

    // A sync that brought changes from another device (issue #104), foreground or background:
    // every screen that stays composed reloads. Each keeps its place by identity -- see
    // CardListScreen's Board reconciliation and CardViewPagerScreen's deckAfterReload.
    LaunchedEffect(Unit) {
        HolderNative.projectDataChanged.collect {
            cardListRefreshKey++
            cardViewRefreshKey++
            connectionsRefreshKey++
        }
    }
    // What the next new card starts with, set by whichever pencil opened the editor: the pencil
    // always means "write a card", and the card starts from wherever you are.
    // Only carries the start from the pencil to the editor it opens: each editor keeps its own copy.
    var newCardStart by remember { mutableStateOf(NewCardStart()) }
    // All Projects' pencil: the start page opens its writing box when it next shows.
    var writeOnStart by remember { mutableStateOf(false) }
    // Non-null only while more than one project exists and pendingSharedContent needs one
    // picked before it can be turned into a card -- see the ProjectPickerDialog call below.
    var sharedContentProjectChoices by remember { mutableStateOf<List<HolderProject>?>(null) }
    // Same role as sharedContentProjectChoices above, but for the "New card" shortcut's own
    // project-choice step -- kept separate rather than merged since the shortcut carries no
    // PendingSharedContent payload to share the same state with.
    var newCardShortcutProjectChoices by remember { mutableStateOf<List<HolderProject>?>(null) }

    // Saves the share as a card in [project] and opens it. The save runs in ShareSaveScope, so
    // a rotation midway doesn't stop it with the card half made; the rebuilt window then only
    // says where the card went.
    suspend fun handleSharedContent(shared: PendingSharedContent, project: HolderProject) {
        onSharedContentTaken(shared)
        val appContext = context.applicationContext
        val save = ShareSaveScope.async { saveSharedContent(appContext, shared, project.projectId) }
        val card = try {
            save.await()
        } catch (cancelled: CancellationException) {
            ShareSaveScope.launch {
                if (save.await() != null) {
                    // The rebuilt window's lists loaded before the card existed.
                    HolderNative.notifyProjectDataChanged(project.projectId)
                    Toast.makeText(appContext, "Saved to ${project.name}", Toast.LENGTH_SHORT).show()
                }
            }
            throw cancelled
        }
        if (card == null) {
            Toast.makeText(appContext, "Couldn't save that to ${project.name}.", Toast.LENGTH_LONG).show()
            return
        }
        selectedCardTitle = card.title
        cardListRefreshKey++
        navController.navigate("projects/${project.projectId}/cards/${card.cardId}")
        if (card.problems.isNotEmpty()) {
            Toast.makeText(appContext, card.problems.joinToString("\n"), Toast.LENGTH_LONG).show()
        }
    }

    // Jumps straight to Recover Project when launched (or resumed) via a .holder file, rather
    // than making the user find the recovery icon themselves after already handing over the
    // file's content. Cleared once handled, so opening the same file again goes there again.
    // The recovery key from an opened file goes to the screen that file opens, once: Import
    // Project opened later by hand starts empty.
    var openedRecoveryToken by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(pendingRecoveryToken) {
        val token = pendingRecoveryToken ?: return@LaunchedEffect
        openedRecoveryToken = token
        navController.navigate("recover-project")
        onRecoveryTokenHandled()
    }

    // Shares text/URL/files straight into a new card, then jumps to it so the user can tidy
    // things up. One project: proceed immediately. More than one: defer to
    // sharedContentProjectChoices below and let ProjectPickerDialog decide. Keyed on
    // pendingSharedContent itself so a second share while already handling one re-fires just
    // like pendingRecoveryToken above.
    LaunchedEffect(pendingSharedContent) {
        val shared = pendingSharedContent ?: return@LaunchedEffect
        val projects = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrNull()
        when {
            projects == null || projects.isEmpty() -> Unit
            projects.size == 1 -> {
                handleSharedContent(shared, projects.single())
                onSharedContentHandled(shared)
            }
            else -> sharedContentProjectChoices = projects
        }
    }

    sharedContentProjectChoices?.let { projects ->
        val shared = pendingSharedContent
        if (shared == null) {
            sharedContentProjectChoices = null
        } else {
            ProjectPickerDialog(
                projects = projects,
                title = "Share to which project?",
                onSelect = { project ->
                    sharedContentProjectChoices = null
                    scope.launch {
                        handleSharedContent(shared, project)
                        onSharedContentHandled(shared)
                    }
                },
                onDismiss = {
                    sharedContentProjectChoices = null
                    onSharedContentHandled(shared)
                },
            )
        }
    }

    // The exact navigation the plain card-list "+" already uses (see onCreateCard on the
    // "projects/{projectId}/cards" route below) -- reused here rather than duplicated so
    // there's one canonical way this app navigates to "new card at project root."
    fun navigateToNewCard(projectId: String, start: NewCardStart = NewCardStart()) {
        newCardStart = start
        navController.navigate("projects/$projectId/cards/new")
    }

    // Where a card goes when the screen it's written from has no project of its own: the one
    // the start page writes into.
    suspend fun defaultProjectId(): String? = withContext(Dispatchers.IO) {
        val projects = runCatching { HolderNative.listProjects() }.getOrDefault(emptyList())
        val chosen = HolderSettings.startDraftProjectId(context).first()
        (projects.firstOrNull { it.projectId == chosen }
            ?: projects.home()
            ?: projects.firstOrNull())?.projectId
    }

    // Jumps straight into a new card when launched via the "New card" static app shortcut
    // (see res/xml/shortcuts.xml). One project: proceed immediately. More than one: defer to
    // newCardShortcutProjectChoices below and let ProjectPickerDialog decide -- same shape as
    // pendingSharedContent's handling above, just without a payload to carry through.
    LaunchedEffect(pendingNewCardShortcut) {
        if (!pendingNewCardShortcut) return@LaunchedEffect
        val projects = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrNull()
        when {
            projects == null || projects.isEmpty() -> onNewCardShortcutHandled()
            projects.size == 1 -> {
                navigateToNewCard(projects.single().projectId)
                onNewCardShortcutHandled()
            }
            else -> newCardShortcutProjectChoices = projects
        }
    }

    newCardShortcutProjectChoices?.let { projects ->
        ProjectPickerDialog(
            projects = projects,
            title = "Pick a project",
            onSelect = { project ->
                newCardShortcutProjectChoices = null
                navigateToNewCard(project.projectId)
                onNewCardShortcutHandled()
            },
            onDismiss = {
                newCardShortcutProjectChoices = null
                onNewCardShortcutHandled()
            },
        )
    }

    // Jumps straight to Settings > Developers > Diagnostics when opened via a background-reliability
    // notification's tap target (see team.holder.android.diagnostics.ReliabilityNotifier) --
    // same onCreate/onNewIntent shape as pendingNewCardShortcut above, just without a
    // project-choice step to defer to.
    // Cold start (issue #447): first save any editor text a previous process didn't get to
    // save, then reopen the card editor that was open when Holder went away -- unless this
    // launch came with somewhere specific to go (a share, a shortcut, a recovery file...).
    LaunchedEffect(Unit) {
        if (!coldStart) return@LaunchedEffect
        val outcomes = withContext(Dispatchers.IO) {
            RecoveryReplay.replay(EditorRecoveryStore.forContext(context), HolderCardWriter)
        }
        val recovered = outcomes.count { it.saved }
        if (recovered > 0) {
            cardListRefreshKey++
            Toast.makeText(
                context,
                if (recovered == 1) "Saved text from your last session" else "Saved text from your last session in $recovered cards",
                Toast.LENGTH_LONG,
            ).show()
        }
        val session = HolderSettings.editorSession(context).first() ?: return@LaunchedEffect
        val elsewhere = launchedWithSomewhereToGo || pendingRecoveryToken != null ||
            pendingSharedContent != null || pendingNewCardShortcut || pendingOpenDiagnostics || pendingOpenContributors != null
        val cardId = session.cardId ?: outcomes.firstOrNull { it.key == session.recoveryKey }?.cardId
        val exists = cardId != null && runCatching {
            withContext(Dispatchers.IO) { HolderNative.getCard(session.projectId, cardId).deletedAt == null }
        }.getOrDefault(false)
        if (elsewhere || !exists) {
            HolderSettings.setEditorSession(context, null)
            return@LaunchedEffect
        }
        selectedCardTitle = runCatching {
            withContext(Dispatchers.IO) { HolderNative.getCard(session.projectId, cardId).title }
        }.getOrDefault("")
        pendingEditCursorOffset = null
        navController.navigate("projects/${session.projectId}/cards/$cardId")
        navController.navigate("projects/${session.projectId}/cards/$cardId/edit")
    }

    LaunchedEffect(pendingOpenContributors) {
        val projectId = pendingOpenContributors ?: return@LaunchedEffect
        val project = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrNull()
            ?.firstOrNull { it.projectId == projectId }
        if (project != null) {
            navController.navigate("projects/${project.projectId}/share/contributors")
        }
        onOpenContributorsHandled()
    }

    LaunchedEffect(pendingOpenDiagnostics) {
        if (pendingOpenDiagnostics) {
            navController.navigate("settings/diagnostics")
            onOpenDiagnosticsHandled()
        }
    }

    // The automatic half of BACKUP_RESTORE_IMPLEMENTATION_PLAN.md step 9: jump straight to
    // Restore Backup if Auto Backup restored a snapshot before this install's first launch
    // (see RestoreOffer). Skipped entirely if a .holder file already claimed the same first-launch
    // moment above -- opening one implies a real recovery path is already in hand, so this
    // doesn't also compete for it. Only on a new window: a rebuilt one (after a rotation) keeps
    // its screens, so the offer, or the import that held it back, is still where it was. Across
    // restarts, Restore Backup disarming the marker once it has read the snapshot is what
    // stops it firing again.
    LaunchedEffect(Unit) {
        if (coldStart && !launchedWithRecoveryKey && RestoreOffer.shouldOffer(context)) {
            navController.navigate("restore-backup")
        }
    }

    // Every way into a card from outside its project's own list (start screen, global search)
    // goes through here, so the card view's title fallback is always set first.
    fun openCard(projectId: String, cardId: String, title: String) {
        selectedCardTitle = title
        navController.navigate("projects/$projectId/cards/$cardId")
    }

    // A pull that kept both devices' versions of some cards, Sync now or a background sync while
    // Holder is open: say so, with a way to review them.
    val snackbarHost = remember { SnackbarHostState() }
    LaunchedEffect(Unit) {
        HolderNative.conflictCopiesArrived.collect { arrived ->
            val cards = if (arrived.count == 1) "1 card was" else "${arrived.count} cards were"
            val result = snackbarHost.showSnackbar(
                message = "$cards changed on two devices. Holder kept both versions.",
                actionLabel = "Review",
                duration = SnackbarDuration.Long,
            )
            if (result == SnackbarResult.ActionPerformed) navController.navigate("conflicts")
        }
    }
    // Text written here clashed with a change made elsewhere to the same card.
    LaunchedEffect(Unit) {
        HolderNative.cardVersionsKept.collect { kept ->
            cardListRefreshKey++
            val result = snackbarHost.showSnackbar(
                message = "This card was also changed elsewhere. Holder kept both versions.",
                actionLabel = "Compare",
                duration = SnackbarDuration.Long,
            )
            if (result == SnackbarResult.ActionPerformed) {
                navController.navigate("projects/${kept.projectId}/conflicts/${kept.copyCardId}")
            }
        }
    }

    Box(Modifier.fillMaxSize()) {
    NavHost(navController = navController, startDestination = "start") {
        // Writing-first start screen (issue #449): quick entry, recent cards across projects,
        // and anything due. The project list is one tap away rather than the front door.
        composable("start") {
            StartScreen(
                refreshKey = cardListRefreshKey,
                onOpenCard = ::openCard,
                onProjectsClick = { only ->
                    // With just one project, the list would be one row: go straight to its cards.
                    if (only != null) {
                        selectedProjectName = only.name
                        navController.navigate("projects/${only.projectId}/cards")
                    } else {
                        navController.navigate("projects")
                    }
                },
                onSearchClick = { navController.navigate("search") },
                onSettingsClick = { navController.navigate("settings") },
                onReviewConflicts = { navController.navigate("conflicts") },
                writeRequested = writeOnStart,
                onWriteRequestHandled = { writeOnStart = false },
            )
        }
        composable("search") {
            SearchScreen(
                onOpenCard = ::openCard,
                onWriteCard = { query ->
                    scope.launch {
                        val projectId = defaultProjectId() ?: return@launch
                        navigateToNewCard(
                            projectId,
                            if (query.isEmpty()) NewCardStart() else NewCardStart(title = query, content = "# $query\n\n"),
                        )
                    }
                },
                onBack = { navController.popBackStack() },
            )
        }
        // ?create=true opens the New project dialog straight away, from the project switcher.
        composable(
            "projects?create={create}",
            arguments = listOf(navArgument("create") { type = NavType.BoolType; defaultValue = false }),
        ) { backStackEntry ->
            ProjectListScreen(
                startCreating = backStackEntry.arguments?.getBoolean("create") == true,
                onWriteCard = {
                    writeOnStart = true
                    navController.popBackStack("start", inclusive = false)
                },
                onBack = { navController.popBackStack() },
                onProjectClick = { project ->
                    selectedProjectName = project.name
                    navController.navigate("projects/${project.projectId}/cards")
                },
                onGitSyncClick = { project ->
                    navController.navigate("projects/${project.projectId}/git-sync")
                },
                onShareProjectClick = { project ->
                    navController.navigate("projects/${project.projectId}/share")
                },
                onProjectSettingsClick = { project ->
                    navController.navigate("projects/${project.projectId}/settings")
                },
                onRecoverProjectClick = {
                    openedRecoveryToken = null
                    navController.navigate("recover-project")
                },
                onUseMyHomeClick = { navController.navigate(if (BuildConfig.UNREVIEWED_ADD_DEVICE) "join-home" else "use-my-home") },
                onSettingsClick = { navController.navigate("settings") },
                onSearchClick = { navController.navigate("search") },
            )
        }
        composable("settings") {
            SettingsScreen(
                onBack = { navController.popBackStack() },
                onAppearanceClick = { navController.navigate("settings/appearance") },
                onEditorClick = { navController.navigate("settings/editor") },
                onBackupClick = { navController.navigate("settings/backup") },
                onSyncClick = { navController.navigate("settings/sync") },
                onStorageClick = { navController.navigate("settings/storage") },
                onPrivacyClick = { navController.navigate("settings/privacy") },
                onLanguagesClick = { navController.navigate("settings/languages") },
                onDevelopersClick = { navController.navigate("settings/developers") },
                onAboutClick = { navController.navigate("settings/about") },
                onRecoverProjectClick = {
                    openedRecoveryToken = null
                    navController.navigate("recover-project")
                },
                onUseMyHomeClick = { navController.navigate(if (BuildConfig.UNREVIEWED_ADD_DEVICE) "join-home" else "use-my-home") },
                onDevicesClick = { navController.navigate("settings/devices") },
            )
        }
        composable("settings/devices") {
            YourDevicesScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/appearance") {
            AppearanceSettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/editor") {
            EditorSettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/backup") {
            BackupSettingsScreen(
                onBack = { navController.popBackStack() },
                onRestoreBackupClick = { navController.navigate("restore-backup") },
            )
        }
        composable("settings/sync") {
            SyncSettingsScreen(
                onBack = { navController.popBackStack() },
                onUseMyHome = { navController.navigate(if (BuildConfig.UNREVIEWED_ADD_DEVICE) "join-home" else "use-my-home") },
                onRecoveryFile = { navController.navigate("use-my-home") },
                browserLauncher = githubBrowserLauncher,
            )
        }
        composable("settings/storage") {
            StorageSettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/privacy") {
            PrivacySettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/languages") {
            LanguagesSettingsScreen(
                onBack = { navController.popBackStack() },
                onTranslationClick = { navController.navigate("settings/languages/translation") },
            )
        }
        composable("settings/languages/translation") {
            TranslationLanguagesScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/developers") {
            DevelopersSettingsScreen(
                onBack = { navController.popBackStack() },
                onDiagnosticsClick = { navController.navigate("settings/diagnostics") },
            )
        }
        composable("settings/diagnostics") {
            DiagnosticsSettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("settings/about") {
            AboutSettingsScreen(onBack = { navController.popBackStack() })
        }
        composable("restore-backup") {
            RestoreBackupScreen(onBack = { navController.popBackStack() })
        }
        composable("join-home") {
            JoinHomeScreen(
                onBack = { navController.popBackStack() },
                onUseFile = { navController.navigate("use-my-home") },
                browserLauncher = githubBrowserLauncher,
            )
        }
        composable("use-my-home") {
            RecoverProjectScreen(
                onBack = { navController.popBackStack() },
                browserLauncher = githubBrowserLauncher,
                asHome = true,
            )
        }
        composable("recover-project") {
            RecoverProjectScreen(
                onBack = { navController.popBackStack() },
                browserLauncher = githubBrowserLauncher,
                initialToken = openedRecoveryToken,
                onOpenProject = { projectId ->
                    // Not the last project's: the card list looks this one's name up.
                    selectedProjectName = ""
                    navController.navigate("projects/$projectId/cards") { popUpTo("recover-project") { inclusive = true } }
                },
            )
        }
        composable("projects/{projectId}/git-sync") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            rememberProjectLoad(projectId)?.getOrNull()?.let { project ->
                GitSyncScreen(
                    project = project,
                    onBack = { navController.popBackStack() },
                    onSetUpSync = { navController.navigate("projects/$projectId/set-up-sync") },
                    browserLauncher = githubBrowserLauncher,
                )
            }
        }
        composable("projects/{projectId}/settings") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            ProjectSettingsScreen(
                projectId = projectId,
                onBack = { navController.popBackStack() },
                onRemoteSettings = { navController.navigate("projects/$projectId/settings/remote") },
                onRecoveryKey = { navController.navigate("projects/$projectId/settings/recovery-key") },
            )
        }
        composable("projects/{projectId}/set-up-sync") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            SetUpSyncScreen(
                projectId = projectId,
                browserLauncher = githubBrowserLauncher,
                onBack = { navController.popBackStack() },
                onAdvanced = { navController.navigate("projects/$projectId/settings/remote") },
                onUseMyHome = { navController.navigate(if (BuildConfig.UNREVIEWED_ADD_DEVICE) "join-home" else "use-my-home") },
                onRecoveryFile = { navController.navigate("use-my-home") },
                // Back to sharing it, if that's what this was for; otherwise into the project,
                // leaving this page and the one that opened it behind.
                doneLabel = "Share it".takeIf { navController.previousBackStackEntry?.destination?.route == "projects/{projectId}/share" },
                onDone = done@{
                    navController.popBackStack()
                    if (navController.currentDestination?.route == "projects/{projectId}/share") return@done
                    navController.popBackStack()
                    if (navController.currentDestination?.route != "projects/{projectId}/cards") {
                        navController.navigate("projects/$projectId/cards")
                    }
                },
            )
        }
        composable("projects/{projectId}/settings/remote") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            RemoteRepositoryScreen(projectId, onBack = { navController.popBackStack() })
        }
        composable("projects/{projectId}/settings/recovery-key") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            ProjectRecoveryKeyScreen(projectId, onBack = { navController.popBackStack() })
        }
        composable("projects/{projectId}/share") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            ShareProjectScreen(
                projectId = projectId,
                onBack = { navController.popBackStack() },
                onSetUpSync = { navController.navigate("projects/$projectId/set-up-sync") },
                onContributors = { navController.navigate("projects/$projectId/share/contributors") },
            )
        }
        composable("projects/{projectId}/share/contributors") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            ContributorsScreen(projectId, onBack = { navController.popBackStack() })
        }
        composable("projects/{projectId}/cards") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            CardListScreen(
                projectId = projectId,
                projectName = selectedProjectName,
                refreshKey = cardListRefreshKey,
                onCardClick = { cardId, title ->
                    selectedCardTitle = title
                    navController.navigate("projects/$projectId/cards/$cardId")
                },
                onCreateCard = { navigateToNewCard(projectId) },
                onCreateChildCard = { card ->
                    navigateToNewCard(projectId, NewCardStart(parentCardId = card.cardId, parentTitle = card.title))
                },
                onTrashClick = { navController.navigate("projects/$projectId/trash") },
                onCalendarClick = { navController.navigate("projects/$projectId/calendar") },
                onBack = { navController.popBackStack() },
                onSwitchProject = { project ->
                    selectedProjectName = project.name
                    // In place of this project, so Back still goes to wherever it was opened from.
                    navController.navigate("projects/${project.projectId}/cards") {
                        popUpTo("projects/{projectId}/cards") { inclusive = true }
                    }
                },
                onAllProjects = { navController.navigate("projects") },
                onNewProject = { navController.navigate("projects?create=true") },
                onSyncClick = { navController.navigate("projects/$projectId/git-sync") },
            )
        }
        composable("projects/{projectId}/calendar") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            CalendarScreen(
                projectId = projectId,
                // Bumped whenever AddMilestoneScreen saves -- the main way this screen's data
                // goes stale from elsewhere; its own remove flow refreshes itself directly.
                refreshKey = connectionsRefreshKey,
                onNavigateToCard = { cardId, title ->
                    selectedCardTitle = title
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$cardId")
                },
                onBack = { navController.popBackStack() },
                onEditMilestone = { milestone ->
                    navController.navigate(
                        "projects/$projectId/cards/${milestone.cardId}/milestones/${milestone.milestoneId}/edit"
                    )
                },
                onWriteCard = { day -> navigateToNewCard(projectId, NewCardStart(milestoneDay = day.toString())) },
            )
        }
        composable("projects/{projectId}/trash") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            TrashScreen(
                projectId = projectId,
                onBack = {
                    // A restore in the trash screen doesn't refresh the card list behind it on
                    // its own -- bump this so the restored card reappears without a manual pull.
                    cardListRefreshKey++
                    navController.popBackStack()
                },
            )
        }
        composable("projects/{projectId}/cards/new") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            // The card is created by the editor's first autosave with text in it (issue #447);
            // there's no Save step here any more.
            // Its own copy, kept with this screen: an editor opened on top (the New card shortcut)
            // can't replace it, and rotating before the first autosave keeps the parent, date, link and tag.
            val start = rememberSaveable(saver = NewCardStart.Saver) { newCardStart }
            CardEditScreen(
                screenTitle = start.tag?.let { "#$it" } ?: "New card",
                initialTitle = start.title,
                initialContent = start.content,
                initialCursorOffset = start.cursor,
                defaultTitle = if (start.parentCardId != null) "Untitled child of ${start.parentTitle}" else "Untitled",
                projectId = projectId,
                parentCardId = start.parentCardId,
                cardId = null,
                newCardTag = start.tag,
                onCardCreated = { newCardId ->
                    cardListRefreshKey++
                    if (start.hasStepAfterCreate) {
                        // On the app's scope: the step must finish even if the editor is left at once.
                        EditorSaveScope.launch {
                            runCatching { withContext(Dispatchers.IO) { start.afterCreate(projectId, newCardId) } }
                                .onFailure { Log.w("Holder", "New card: the step after creating it failed (${it::class.java.simpleName})") }
                            withContext(Dispatchers.Main) {
                                connectionsRefreshKey++
                                cardListRefreshKey++
                            }
                        }
                    }
                },
                onDone = {
                    cardListRefreshKey++
                    navController.popBackStack()
                },
            )
        }
        composable("projects/{projectId}/cards/{cardId}") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            CardViewPagerScreen(
                cardId = cardId,
                projectId = projectId,
                cardTitle = selectedCardTitle,
                refreshKey = cardViewRefreshKey,
                onEdit = { activeCardId, title, text, cursorOffset ->
                    selectedCardTitle = title
                    selectedCardText = text
                    pendingEditCursorOffset = cursorOffset
                    navController.navigate("projects/$projectId/cards/$activeCardId/edit")
                },
                onNavigateToCard = { targetCardId, title ->
                    selectedCardTitle = title
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$targetCardId")
                },
                onNavigateToTag = { tag ->
                    navController.navigate("projects/$projectId/tags/${URLEncoder.encode(tag, "UTF-8")}")
                },
                onConnectionsClick = { activeCardId ->
                    navController.navigate("projects/$projectId/cards/$activeCardId/connections")
                },
                onCompareConflict = { copyId -> navController.navigate("projects/$projectId/conflicts/$copyId") },
                onCreateChildCard = { activeCardId ->
                    // selectedCardTitle already holds this exact card's title -- it's what's
                    // currently on screen for the pencil to have been tapped from (kept in sync
                    // by onPageChanged below for a swiped-to sibling too).
                    navigateToNewCard(projectId, NewCardStart(parentCardId = activeCardId, parentTitle = selectedCardTitle))
                },
                onDeleted = {
                    cardListRefreshKey++
                    navController.popBackStack()
                },
                // "Up" to the project's card list in one tap, however many connection/tag hops
                // got here -- CardViewScreen is the only screen that chains into itself, so it's
                // the only back arrow that needs to jump rather than pop one level. The system
                // back gesture still retraces those hops one at a time on its own.
                // Opened from the start screen or global search, the project's card list was never
                // on the back stack; fall back to the start screen in that case.
                onBack = {
                    navController.popBackStack("projects/$projectId/cards", inclusive = false) ||
                        navController.popBackStack("start", inclusive = false)
                },
                // Swiping to a sibling never calls onNavigateToCard (see CardViewPagerScreen's
                // doc comment), so without this, selectedCardTitle would keep reporting whichever
                // card was last explicitly navigated to -- stale the moment Edit/Tools/Connections
                // is tapped on a swiped-to card instead.
                onPageChanged = { _, title -> selectedCardTitle = title },
                onHistoryClick = { activeCardId -> navController.navigate("projects/$projectId/cards/$activeCardId/history") },
                onMoved = { cardListRefreshKey++ },
            )
        }
        composable("projects/{projectId}/tags/{tag}") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val tag = URLDecoder.decode(backStackEntry.arguments?.getString("tag").orEmpty(), "UTF-8")
            TagResultsScreen(
                projectId = projectId,
                tag = tag,
                onWriteCard = { navigateToNewCard(projectId, NewCardStart(tag = tag)) },
                onNavigateToCard = { targetCardId, title ->
                    selectedCardTitle = title
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$targetCardId")
                },
                onBack = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/connections") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            ToolsScreen(
                cardId = cardId,
                projectId = projectId,
                cardTitle = selectedCardTitle,
                refreshKey = connectionsRefreshKey,
                onNavigateToCard = { targetCardId, title ->
                    selectedCardTitle = title
                    cardViewRefreshKey++
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$targetCardId")
                },
                onConnectionsClick = {
                    navController.navigate("projects/$projectId/cards/$cardId/connections/detail")
                },
                onResourcesClick = {
                    navController.navigate("projects/$projectId/cards/$cardId/resources")
                },
                onMilestonesClick = {
                    navController.navigate("projects/$projectId/cards/$cardId/calendar")
                },
                onHistoryClick = {
                    navController.navigate("projects/$projectId/cards/$cardId/history")
                },
                onTagClick = { tag ->
                    navController.navigate("projects/$projectId/tags/${URLEncoder.encode(tag, "UTF-8")}")
                },
                onBack = {
                    // Refreshes CardViewScreen's connections summary in case a connection,
                    // resource, or milestone was added or removed somewhere under Tools -- it
                    // doesn't otherwise notice since it stays on the back stack rather than
                    // recomposing from scratch.
                    cardViewRefreshKey++
                    navController.popBackStack()
                },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/connections/detail") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            ConnectionsScreen(
                cardId = cardId,
                projectId = projectId,
                cardTitle = selectedCardTitle,
                refreshKey = connectionsRefreshKey,
                onAddConnection = {
                    navController.navigate("projects/$projectId/cards/$cardId/connections/add")
                },
                onWriteCard = {
                    navigateToNewCard(
                        projectId,
                        NewCardStart(relatedToCardId = cardId),
                    )
                },
                onNavigateToCard = { targetCardId, title ->
                    selectedCardTitle = title
                    cardViewRefreshKey++
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$targetCardId")
                },
                onBack = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/resources") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            ResourcesScreen(
                projectId = projectId,
                cardId = cardId,
                cardTitle = selectedCardTitle,
                refreshKey = connectionsRefreshKey,
                onBack = {
                    // Same reasoning as ToolsScreen's onBack: an attach here wouldn't otherwise
                    // be noticed by the Tools dashboard or CardViewScreen sitting below on the
                    // back stack.
                    connectionsRefreshKey++
                    navController.popBackStack()
                },
                onInsertText = { text ->
                    selectedCardText = null
                    pendingEditCursorOffset = null
                    navController.editWithAttachmentText(projectId, cardId, text)
                },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/calendar") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            CalendarScreen(
                projectId = projectId,
                // Bumped whenever AddMilestoneScreen saves -- the main way this screen's data
                // goes stale from elsewhere; its own remove flow refreshes itself directly.
                refreshKey = connectionsRefreshKey,
                onNavigateToCard = { targetCardId, title ->
                    selectedCardTitle = title
                    cardListRefreshKey++
                    navController.navigate("projects/$projectId/cards/$targetCardId")
                },
                onBack = { navController.popBackStack() },
                onAddMilestone = {
                    navController.navigate("projects/$projectId/cards/$cardId/milestones/add")
                },
                onEditMilestone = { milestone ->
                    navController.navigate(
                        "projects/$projectId/cards/${milestone.cardId}/milestones/${milestone.milestoneId}/edit"
                    )
                },
                onWriteCard = { day -> navigateToNewCard(projectId, NewCardStart(milestoneDay = day.toString())) },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/history") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            CardHistoryScreen(
                refreshKey = cardViewRefreshKey,
                cardId = cardId,
                projectId = projectId,
                cardTitle = selectedCardTitle,
                onRestored = {
                    // A restore rewrites this card's content (and possibly its title), so
                    // CardViewScreen must reload when it's revealed again -- same rationale as
                    // Connections' onBack bump above. The list's summary/title can change too.
                    cardViewRefreshKey++
                    cardListRefreshKey++
                },
                onBack = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/connections/add") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            AddConnectionScreen(
                fromCardId = cardId,
                projectId = projectId,
                onAdded = {
                    connectionsRefreshKey++
                    navController.popBackStack()
                },
                onCancel = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/milestones/add") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            AddMilestoneScreen(
                cardId = cardId,
                projectId = projectId,
                onAdded = {
                    connectionsRefreshKey++
                    navController.popBackStack()
                },
                onCancel = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/cards/{cardId}/milestones/{milestoneId}/edit") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            val milestoneId = backStackEntry.arguments?.getString("milestoneId").orEmpty()
            // listCardMilestones rather than a single-milestone lookup -- there's no native
            // get-one-milestone-by-id entry point, and the card's full list is cheap. Renders
            // nothing until the lookup resolves (a missing/mismatched milestoneId also just
            // leaves this route blank rather than crashing).
            val existingMilestone by produceState<HolderMilestone?>(initialValue = null, cardId, milestoneId) {
                value = runCatching {
                    withContext(Dispatchers.IO) {
                        HolderNative.listCardMilestones(projectId, cardId).firstOrNull { it.milestoneId == milestoneId }
                    }
                }.getOrNull()
            }
            existingMilestone?.let { milestone ->
                AddMilestoneScreen(
                    cardId = cardId,
                    projectId = projectId,
                    existingMilestone = milestone,
                    onAdded = {
                        connectionsRefreshKey++
                        navController.popBackStack()
                    },
                    onCancel = { navController.popBackStack() },
                )
            }
        }
        composable("projects/{projectId}/cards/{cardId}/edit") { backStackEntry ->
            val projectId = backStackEntry.arguments?.getString("projectId").orEmpty()
            val cardId = backStackEntry.arguments?.getString("cardId").orEmpty()
            // Normally the card view hands over the content it's showing. Reopened after a cold
            // start (or recreated by Android), there's nothing handed over, so load it -- an
            // editor seeded with "" would treat the whole card as new text.
            val handedOver = selectedCardText?.takeIf { it.cardId == cardId }
            val loaded by produceState(initialValue = handedOver, cardId) {
                if (value == null) {
                    value = runCatching {
                        withContext(Dispatchers.IO) { HolderNative.getStoredCard(projectId, cardId) }
                    }.getOrNull()
                }
            }
            val card = loaded ?: return@composable
            CardEditScreen(
                screenTitle = "Edit card",
                initialTitle = card.text.title,
                initialContent = card.text.content,
                initialRevision = card.revision,
                writtenByAi = card.writtenByAi,
                initialCursorOffset = pendingEditCursorOffset,
                projectId = projectId,
                cardId = cardId,
                onDone = {
                    cardViewRefreshKey++
                    cardListRefreshKey++
                    navController.popBackStack()
                },
                // Pops back two levels (past the now-nonexistent card's own view), not the one
                // level onDone above uses -- same target route CardViewPagerScreen's own
                // onBack already jumps to for the same "up to the list" reason, falling back to
                // the start screen when the list was never on the back stack.
                onDeleted = {
                    cardListRefreshKey++
                    navController.popBackStack("projects/$projectId/cards", inclusive = false) ||
                        navController.popBackStack("start", inclusive = false)
                },
            )
        }
        // Cards a pull kept both devices' versions of, and comparing one pair.
        composable("conflicts") {
            ConflictListScreen(
                refreshKey = cardListRefreshKey,
                onOpen = { projectId, copyId -> navController.navigate("projects/$projectId/conflicts/$copyId") },
                onBack = { navController.popBackStack() },
            )
        }
        composable("projects/{projectId}/conflicts/{copyId}") { backStackEntry ->
            ConflictCompareScreen(
                projectId = backStackEntry.arguments?.getString("projectId").orEmpty(),
                copyId = backStackEntry.arguments?.getString("copyId").orEmpty(),
                onDone = { navController.popBackStack() },
                onBack = { navController.popBackStack() },
            )
        }
    }
    SnackbarHost(
        snackbarHost,
        Modifier.align(Alignment.BottomCenter).navigationBarsPadding().imePadding(),
    )
    }
}

/** What a new card starts with: the card it's a child of, text already in it, and a step to
 * take once it exists (a date on it, a connection to it, a tag). Set by whichever pencil opened it. */
data class NewCardStart(
    val parentCardId: String? = null,
    val parentTitle: String = "",
    val title: String = "",
    val content: String = "",
    // Where the cursor starts in content; null for the end.
    val cursor: Int? = null,
    // Kept as data, not as a step to run, so it survives the activity being recreated.
    // An all-day milestone on this ISO date (from a calendar day).
    val milestoneDay: String? = null,
    // A related_to link from this card (written from its Connections).
    val relatedToCardId: String? = null,
    // A tag for the card (written from the tag's own page), kept out of its text. The editor
    // adds it as part of saving the new card.
    val tag: String? = null,
) {
    val hasStepAfterCreate: Boolean get() = milestoneDay != null || relatedToCardId != null

    /** What follows creating the card: its date, as Add milestone stores one (local midnight) and its link. */
    fun afterCreate(projectId: String, cardId: String) {
        milestoneDay?.let { day ->
            val startAt = LocalDate.parse(day).atStartOfDay(ZoneId.systemDefault()).toEpochSecond()
            HolderNative.addCardMilestone(projectId, cardId, startAt = startAt, allDay = true)
        }
        relatedToCardId?.let { HolderNative.addCardLink(projectId, it, cardId, "related_to") }
    }

    companion object {
        val Saver = mapSaver(
            save = { s ->
                mapOf(
                    "parentCardId" to s.parentCardId, "parentTitle" to s.parentTitle, "title" to s.title,
                    "content" to s.content, "cursor" to s.cursor, "milestoneDay" to s.milestoneDay,
                    "relatedToCardId" to s.relatedToCardId, "tag" to s.tag,
                )
            },
            restore = { m ->
                NewCardStart(
                    parentCardId = m["parentCardId"] as String?, parentTitle = m["parentTitle"] as String,
                    title = m["title"] as String, content = m["content"] as String, cursor = m["cursor"] as Int?,
                    milestoneDay = m["milestoneDay"] as String?, relatedToCardId = m["relatedToCardId"] as String?,
                    tag = m["tag"] as String?,
                )
            },
        )
    }
}

