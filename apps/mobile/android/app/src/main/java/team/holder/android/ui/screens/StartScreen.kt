package team.holder.android.ui.screens

import android.content.res.Configuration
import android.text.format.DateUtils
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.VisibilityThreshold
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.imeAnimationSource
import androidx.compose.foundation.layout.imeAnimationTarget
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.rememberTextFieldState
import androidx.compose.foundation.text.input.setTextAndPlaceCursorAtEnd
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.List
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Warning
import androidx.compose.material3.AssistChip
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
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.layout.layout
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.HolderSettings
import team.holder.android.titleFromFirstLine
import team.holder.android.ui.markdown.CompactWritingBar
import team.holder.android.ui.markdown.HolderMarkdownEditor
import team.holder.android.ui.markdown.MarkdownFormattingToolbar
import team.holder.android.ui.markdown.UndoRedoButtons
import team.holder.android.ui.markdown.compactWritingRoom

/**
 * Holder's start screen: what needs attention (a milestone strip, only when something is due),
 * a quick-entry editor for capturing a new card without navigating anywhere, and the most
 * recently edited cards across every project. See issue #449.
 *
 * Layout and motion were settled with a mockup on a phone; the parts worth knowing:
 *  - While the keyboard is up, the strip and Recent collapse (and, in landscape, the app bar) so
 *    the editor gets the whole screen. All of it is driven by the keyboard's own inset progress,
 *    not by separate timed animations, which made the editor visibly bounce.
 *  - The page is one list: the strip, the editor, then every card from the most recently edited
 *    to the oldest, loaded a page at a time as it scrolls. At rest the editor fills what the cards
 *    leave on screen, but at least half the height. Once it scrolls away, a Write button brings
 *    it back.
 */
private val STRIP_MAX_HEIGHT = 112.dp

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun StartScreen(
    refreshKey: Int,
    onOpenCard: (projectId: String, cardId: String, title: String) -> Unit,
    /** Given the only project when there's just one, to open its cards rather than the list. */
    onProjectsClick: (onlyProject: HolderProject?) -> Unit,
    onSearchClick: () -> Unit,
    onSettingsClick: () -> Unit,
    onReviewConflicts: () -> Unit = {},
    // A pencil elsewhere (All Projects) sent us here to write: open the box once, then report it.
    writeRequested: Boolean = false,
    onWriteRequestHandled: () -> Unit = {},
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val focusManager = LocalFocusManager.current
    val keyboard = LocalSoftwareKeyboardController.current
    val snackbar = remember { SnackbarHostState() }
    val listState = rememberLazyListState()
    val editorFocus = remember { FocusRequester() }
    var editorFocused by remember { mutableStateOf(false) }
    // Heights of everything on the page but the editor, by item key, for sizing the editor.
    val otherHeights = remember { mutableStateMapOf<Any, Int>() }
    val editorOutOfSight by remember {
        derivedStateOf { listState.layoutInfo.visibleItemsInfo.none { it.key == EDITOR_KEY } }
    }
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    var data by remember { mutableStateOf<StartScreenData?>(null) }
    var loadError by remember { mutableStateOf<String?>(null) }
    var reloadKey by remember { mutableStateOf(0) }
    var highlightedCardId by remember { mutableStateOf<String?>(null) }

    // Null until the persisted draft has been read, so an empty initial value never overwrites it.
    var draft by remember { mutableStateOf<String?>(null) }
    var draftProjectId by remember { mutableStateOf<String?>(null) }
    // The text field's own state, which typing and the formatting bar edit. draft only follows
    // it (for saving and restoring), so anything that sets the text goes through setDraft.
    val draftState = rememberTextFieldState()
    fun setDraft(text: String) {
        draftState.setTextAndPlaceCursorAtEnd(text)
        // A fresh start each time: undo shouldn't bring back a card that has just been saved
        // (the snackbar's Undo is for that).
        draftState.undoState.clearHistory()
        draft = text
    }
    LaunchedEffect(Unit) {
        snapshotFlow { draftState.text.toString() }.collect { if (draft != null) draft = it }
    }
    var saving by remember { mutableStateOf(false) }

    LaunchedEffect(Unit) {
        draftProjectId = HolderSettings.startDraftProjectId(context).first()
        val stored = HolderSettings.startDraft(context).first()
        if (draft == null) setDraft(stored)
    }
    LaunchedEffect(draft) {
        val text = draft ?: return@LaunchedEffect
        delay(300)
        HolderSettings.setStartDraft(context, text)
    }
    // Going into the background: write the draft now rather than after the debounce, in case
    // Android ends the process before it fires (issue #447: every keypress is kept).
    val lifecycleOwner = LocalLifecycleOwner.current
    val latestDraft by rememberUpdatedState(draft)
    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_STOP) {
                latestDraft?.let { text -> EditorSaveScope.launch { HolderSettings.setStartDraft(context, text) } }
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }
    // Recent grows as it scrolls. How far it had got is saved, so coming back from a card reloads
    // as many as before (up to START_RELOAD_MAX) and the list can put you back where you were.
    var recentCards by remember { mutableStateOf<List<StartRecentCard>?>(null) }
    var recentSources by remember { mutableStateOf<List<RecentSource>>(emptyList()) }
    var recentWanted by rememberSaveable { mutableIntStateOf(START_RECENT_PAGE) }
    var loadingMore by remember { mutableStateOf(false) }
    var loadMoreFailed by remember { mutableStateOf(false) }
    // Bumped by every full load, so a page that was still loading when one landed is dropped.
    var loadGeneration by remember { mutableIntStateOf(0) }

    LaunchedEffect(refreshKey, reloadKey) {
        val count = startReloadCount(maxOf(recentWanted, recentCards?.size ?: 0))
        runCatching { withContext(Dispatchers.IO) { loadStartScreenData(recentCount = count) } }
            .onSuccess {
                data = it
                recentCards = it.recentCards
                recentSources = it.recentSources
                loadError = null
                loadMoreFailed = false
                loadGeneration++
            }
            .onFailure { loadError = it.message ?: it::class.java.simpleName }
    }

    fun loadMore() {
        if (loadingMore || loadMoreFailed || recentCards == null || recentSources.allShown()) return
        loadingMore = true
        val generation = loadGeneration
        val sources = recentSources
        scope.launch(Dispatchers.Main.immediate) {
            val result = runCatching {
                withContext(Dispatchers.IO) { takeRecent(sources, START_RECENT_PAGE, ::fetchRecentPage) }
            }
            if (generation == loadGeneration) {
                result.onSuccess { (cards, next) ->
                    val shown = recentCards.orEmpty()
                    val keys = shown.mapTo(HashSet()) { it.key }
                    // Pages follow on from the last card's date and ID, so a card shouldn't come
                    // round twice; this is only a safeguard against a duplicate key crashing the list.
                    recentCards = shown + cards.filter { it.key !in keys }
                    recentSources = next
                    recentWanted = recentCards.orEmpty().size
                }.onFailure { loadMoreFailed = true }
            }
            loadingMore = false
        }
    }
    // Cards a pull kept both devices' versions of, waiting for a choice.
    var conflictCount by remember { mutableIntStateOf(0) }
    LaunchedEffect(refreshKey, reloadKey) {
        conflictCount = runCatching { withContext(Dispatchers.IO) { HolderNative.listAllConflictCopies().size } }
            .getOrDefault(conflictCount)
    }

    val projects = data?.projects.orEmpty()
    val multipleProjects = projects.size > 1
    val homeProject = projects.firstOrNull { it.name == HolderNative.DEFAULT_PROJECT_NAME } ?: projects.firstOrNull()
    val selectedProject = projects.firstOrNull { it.projectId == draftProjectId } ?: homeProject

    // Keyboard progress, 0 (down) to 1 (up), read from the IME insets every frame. Everything
    // that makes room for the editor is driven from this one value so it moves with the keyboard.
    val density = LocalDensity.current
    // The formatting bar's height, measured once shown; a typical height until then.
    var barHeight by remember { mutableIntStateOf(with(density) { 44.dp.roundToPx() }) }
    val imeNow = WindowInsets.ime.getBottom(density)
    val imeFull = maxOf(
        WindowInsets.imeAnimationSource.getBottom(density),
        WindowInsets.imeAnimationTarget.getBottom(density),
        imeNow,
    )
    val imeProgress = if (imeFull > 0) imeNow.toFloat() / imeFull else 0f
    val visibleFraction = 1f - imeProgress
    // Once the keyboard is fully up, put the editor back at the top. The scroll started on focus
    // can be cut short as the keyboard opens (the text field scrolls itself to show the cursor),
    // leaving the editor's top under the app bar.
    val keyboardUp = imeProgress >= 1f
    // Short of room with the keyboard up (a phone on its side): one bar at the top, as in the
    // card editor, and the box takes everything below it.
    val compact = compactWritingRoom() && editorFocused
    val capitalizeSentences = !HolderSettings.manualCapitalization(context).collectAsState(initial = false).value
    // Back to the top to write, with the keyboard up.
    suspend fun startWriting() {
        // From far down, jump rather than animate through every row on the way.
        if (listState.firstVisibleItemIndex > 20) listState.scrollToItem(0) else listState.animateScrollToItem(0)
        editorFocus.requestFocus()
        keyboard?.show()
    }
    // Once the page has finished arriving: focus asked for mid-transition is dropped.
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    LaunchedEffect(writeRequested, data != null) {
        if (writeRequested && data != null) {
            lifecycle.currentStateFlow.first { it.isAtLeast(Lifecycle.State.RESUMED) }
            // Not in this effect: clearing the request restarts it, which would cancel the writing.
            scope.launch { startWriting() }
            onWriteRequestHandled()
        }
    }
    // The keyboard's full height, remembered from the last time it was up here, so the editor can
    // rest at the size it will have when writing and the keyboard slides in under it. Portrait
    // only for now: landscape keeps its own rules.
    val knownKeyboard by remember(landscape) { HolderSettings.startKeyboardHeight(context, landscape) }
        .collectAsState(initial = 0)
    LaunchedEffect(keyboardUp, landscape) {
        if (keyboardUp && imeFull > 0 && imeFull != knownKeyboard) {
            HolderSettings.setStartKeyboardHeight(context, landscape, imeFull)
        }
    }
    LaunchedEffect(editorFocused, keyboardUp) {
        if (editorFocused && keyboardUp) listState.animateScrollToItem(0)
    }

    fun save() {
        val text = draft?.takeIf { it.isNotBlank() } ?: return
        val project = selectedProject ?: return
        if (saving) return
        saving = true
        // Explicitly Main: under the Compose test harness the scope's dispatcher doesn't bring
        // us back to the main thread after withContext(IO), and clearFocus/hide touch Views.
        // Same reason the new-card route wraps its post-save work in Main.immediate.
        scope.launch(Dispatchers.Main.immediate) {
            val result = runCatching {
                withContext(Dispatchers.IO) {
                    HolderNative.createCard(project.projectId, titleFromFirstLine(text).ifBlank { "Untitled" }, text)
                }
            }
            saving = false
            result.onSuccess { card ->
                setDraft("")
                focusManager.clearFocus()
                keyboard?.hide()
                highlightedCardId = card.cardId
                reloadKey++
                val choice = snackbar.showSnackbar(
                    message = if (multipleProjects) "Saved to ${project.name}" else "Card saved",
                    actionLabel = "Undo",
                    // Long: Undo is the only way back from an accidental save here.
                    duration = SnackbarDuration.Long,
                )
                if (choice == SnackbarResult.ActionPerformed) {
                    val undone = runCatching {
                        withContext(Dispatchers.IO) { HolderNative.deleteCard(project.projectId, card.cardId) }
                    }
                    if (undone.isSuccess) {
                        if (draft.isNullOrEmpty()) setDraft(text)
                        reloadKey++
                    } else {
                        snackbar.showSnackbar("Couldn't undo: ${undone.exceptionOrNull()?.message.orEmpty()}")
                    }
                }
            }.onFailure {
                snackbar.showSnackbar("Couldn't save card: ${it.message ?: it::class.java.simpleName}")
            }
        }
    }

    Scaffold(
        topBar = {
            if (compact) {
                CompactWritingBar(
                    state = draftState,
                    trailing = {
                        UndoRedoButtons(draftState.undoState)
                        IconButton(
                            onClick = ::save,
                            enabled = draftState.text.isNotBlank() && !saving && selectedProject != null,
                        ) {
                            Icon(Icons.Filled.Check, contentDescription = "Save card")
                        }
                    },
                )
            } else {
            // Status-bar padding sits outside the collapsing part, so the editor never slides
            // under the status bar once the app bar has collapsed (landscape, keyboard up).
            Box(Modifier.windowInsetsPadding(TopAppBarDefaults.windowInsets.only(WindowInsetsSides.Top))) {
                Box(Modifier.collapseVertically(if (landscape) visibleFraction else 1f)) {
                    TopAppBar(
                        windowInsets = TopAppBarDefaults.windowInsets.only(WindowInsetsSides.Horizontal),
                        title = { Text("Holder") },
                        actions = {
                            IconButton(onClick = onSearchClick) {
                                Icon(Icons.Filled.Search, contentDescription = "Search")
                            }
                            IconButton(onClick = { onProjectsClick(projects.singleOrNull()) }) {
                                Icon(Icons.AutoMirrored.Filled.List, contentDescription = "Projects")
                            }
                            IconButton(onClick = onSettingsClick) {
                                Icon(Icons.Filled.Settings, contentDescription = "Settings")
                            }
                        },
                    )
                }
            }
            }
        },
        snackbarHost = { SnackbarHost(snackbar) },
        floatingActionButton = {
            // Back to the top to write, once the editor has scrolled out of sight.
            AnimatedVisibility(visible = editorOutOfSight, enter = scaleIn() + fadeIn(), exit = scaleOut() + fadeOut()) {
                FloatingActionButton(onClick = { scope.launch { startWriting() } }) {
                    Icon(Icons.Filled.Edit, contentDescription = "Write a card")
                }
            }
        },
    ) { padding ->
        Box(
            modifier = Modifier
                .padding(padding)
                // Without this, imePadding re-adds the nav-bar inset Scaffold already applied,
                // leaving a gap above the keyboard.
                .consumeWindowInsets(padding)
                .imePadding()
                .fillMaxSize(),
        ) {
        BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
            // Expanded in landscape, a fixed cap left the editor only a sliver (seen on a Pixel 6
            // emulator with 3-button navigation), so there it's a quarter of the height instead.
            val stripCap = if (landscape) minOf(STRIP_MAX_HEIGHT, maxHeight * 0.25f) else STRIP_MAX_HEIGHT
            val milestones = data?.milestones.orEmpty()
            val recent = recentCards
            val listKeys = buildList {
                if (milestones.isNotEmpty()) add(STRIP_KEY)
                if (conflictCount > 0) add(CONFLICTS_KEY)
                add(RECENT_HEADER_KEY)
                recent?.forEach { add(it.key) }
            }
            // At rest the editor takes whatever the rest of the page leaves on screen, so with only
            // a few cards it fills the gap, but never less than half the height (70% in landscape)
            // less the strip. As the keyboard comes up it grows to the whole screen.
            val viewport = constraints.maxHeight
            // Both ends of the editor's movement come from the page's height with the keyboard
            // down and with it fully up, which hold still while the keyboard moves; worked out
            // from the shrinking space above the keyboard instead, the editor swelled and shrank.
            // The navigation bar is already outside this page, so the keyboard covers that much less.
            val navBottom = WindowInsets.navigationBars.getBottom(density)
            val closedViewport = viewport + (imeNow - navBottom).coerceAtLeast(0)
            val openViewport = closedViewport - (imeFull - navBottom).coerceAtLeast(0)
            val minimum = closedViewport * (if (landscape) 0.7f else 0.5f) - (otherHeights[STRIP_KEY] ?: 0)
            // Rows the editor pushes off screen are never laid out, so they're never measured:
            // until they are, each counts as a typical row.
            val typicalRow = with(density) { TYPICAL_ROW_HEIGHT.roundToPx() }
            val others = listKeys.sumOf { otherHeights[it] ?: typicalRow }
            // The size it will have with the keyboard up, once the keyboard's height is known, even
            // with only a few cards below: the same size resting and writing, on every phone.
            val writingSize = if (!landscape && knownKeyboard > 0) {
                closedViewport - (knownKeyboard - navBottom).coerceAtLeast(0) - barHeight
            } else {
                null
            }
            val resting = if (writingSize != null) {
                writingSize.toFloat().coerceIn(0f, closedViewport.toFloat())
            } else {
                (closedViewport - others).toFloat().coerceIn(minimum.coerceAtLeast(0f), closedViewport.toFloat())
            }
            // The formatting bar sits over the bottom of the page while writing, so the editor
            // makes room for it in step with the keyboard: one movement, not a jump at the end.
            val barReserve = if (editorFocused && !compact) barHeight else 0
            val editorHeight = with(density) {
                if (compact) viewport.toDp() else (resting + (openViewport - barReserve - resting) * imeProgress).toDp()
            }
            fun Modifier.measured(key: Any) = onSizeChanged { otherHeights[key] = it.height }

            // Shown once the first load is in, so a list coming back from a card can be put back
            // where it was rather than clamped to the few items that exist before then.
            if (data != null || loadError != null) LazyColumn(
                state = listState,
                // Room at the end so the Write button never covers the last card.
                contentPadding = PaddingValues(bottom = 88.dp),
                // While writing, the editor stays put: the page can't be scrolled out from under it.
                // Once the keyboard is closed, the list scrolls again.
                userScrollEnabled = !(editorFocused && imeProgress > 0f),
                modifier = Modifier.fillMaxSize(),
            ) {
                if (milestones.isNotEmpty()) {
                    item(key = STRIP_KEY) {
                        Box(Modifier.measured(STRIP_KEY).collapseVertically(visibleFraction)) {
                            MilestoneStrip(
                                milestones = milestones,
                                compact = landscape,
                                showProject = multipleProjects,
                                hiddenByKeyboard = imeProgress >= 1f,
                                maxHeight = stripCap,
                                onOpen = { onOpenCard(it.projectId, it.cardId, it.cardTitle) },
                            )
                        }
                    }
                }

                item(key = EDITOR_KEY) {
                    QuickEntry(
                        state = draftState,
                        onSave = ::save,
                        saving = saving,
                        showDraftHint = imeProgress == 0f && !draft.isNullOrBlank(),
                        selectedProject = selectedProject,
                        projects = projects,
                        showProjectPicker = multipleProjects,
                        onProjectChange = { project ->
                            draftProjectId = project.projectId
                            scope.launch { HolderSettings.setStartDraftProjectId(context, project.projectId) }
                        },
                        focusRequester = editorFocus,
                        compact = compact,
                        capitalizeSentences = capitalizeSentences,
                        showUndo = editorFocused,
                        onFocusChange = { focused ->
                            editorFocused = focused
                            // Starting to write scrolls the editor back to the top, if it's partly off it.
                            if (focused) scope.launch { listState.animateScrollToItem(0) }
                        },
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(editorHeight)
                            .padding(horizontal = 12.dp, vertical = 8.dp),
                    )
                }

                // Everything below the editor fades as the keyboard comes up.
                val fade = Modifier.graphicsLayer { alpha = visibleFraction }
                if (conflictCount > 0) {
                    item(key = CONFLICTS_KEY) {
                        Box(fade.measured(CONFLICTS_KEY)) { ConflictBanner(conflictCount, onReviewConflicts) }
                    }
                }
                item(key = RECENT_HEADER_KEY) {
                    Column(fade.measured(RECENT_HEADER_KEY)) {
                        Text(
                            "Recent",
                            style = MaterialTheme.typography.titleSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.padding(start = 16.dp, top = 4.dp, bottom = 4.dp),
                        )
                        when {
                            loadError != null && recent == null -> RecentMessage("Couldn't load recent cards: $loadError")
                            recent?.isEmpty() == true -> RecentMessage("Cards you write or edit will show up here.")
                        }
                    }
                }
                items(recent.orEmpty(), key = { it.key }) { card ->
                    // Rows spring into place when cards come and go, but not while the keyboard
                    // moves: then they follow the editor exactly rather than chasing it.
                    Column(
                        fade.measured(card.key).animateItem(
                            placementSpec = if (imeProgress == 0f) {
                                spring(stiffness = Spring.StiffnessMediumLow, visibilityThreshold = IntOffset.VisibilityThreshold)
                            } else {
                                null
                            },
                        ),
                    ) {
                        RecentCardRow(
                            card = card,
                            showProject = multipleProjects,
                            highlighted = card.cardId == highlightedCardId,
                            onHighlightDone = { if (highlightedCardId == card.cardId) highlightedCardId = null },
                            onClick = { onOpenCard(card.projectId, card.cardId, card.title) },
                        )
                        HorizontalDivider()
                    }
                }
                if (loadingMore || loadMoreFailed) {
                    item(key = MORE_KEY) {
                        Box(fade.fillMaxWidth().padding(16.dp), contentAlignment = Alignment.Center) {
                            if (loadMoreFailed) {
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    Text(
                                        "Couldn't load more cards",
                                        style = MaterialTheme.typography.bodyMedium,
                                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                                    )
                                    TextButton(onClick = { loadMoreFailed = false; loadMore() }) { Text("Try again") }
                                }
                            } else {
                                CircularProgressIndicator(Modifier.size(24.dp), strokeWidth = 2.dp)
                            }
                        }
                    }
                }
            }
        }
            // The editor's formatting bar, above the keyboard while writing here too.
            if (editorFocused && imeProgress > 0f && !compact) {
                MarkdownFormattingToolbar(
                    state = draftState,
                    modifier = Modifier
                        .align(Alignment.BottomCenter)
                        .fillMaxWidth()
                        .onSizeChanged { barHeight = it.height },
                )
            }
        }
    }

    // Near the end of what's loaded, fetch the next cards. Keyed on the sources too, so a page
    // that still leaves the end in sight is followed by another.
    val nearEnd by remember {
        derivedStateOf {
            val info = listState.layoutInfo
            val last = info.visibleItemsInfo.lastOrNull()?.index ?: return@derivedStateOf false
            last >= info.totalItemsCount - LOAD_MORE_WITHIN
        }
    }
    LaunchedEffect(nearEnd, recentSources, loadMoreFailed) { if (nearEnd) loadMore() }
}

private const val STRIP_KEY = "start:strip"
private const val EDITOR_KEY = "start:editor"
private const val CONFLICTS_KEY = "start:conflicts"
private const val RECENT_HEADER_KEY = "start:recent"
private const val MORE_KEY = "start:more"

/** A two-line card row and its divider, for sizing the editor before the rows are measured. */
private val TYPICAL_ROW_HEIGHT = 73.dp

/** How close to the end of the loaded cards (in rows) the next page is fetched. */
private const val LOAD_MORE_WITHIN = 8

private val StartRecentCard.key: String get() = "$projectId/$cardId"

@Composable
private fun RecentMessage(text: String) {
    Text(
        text,
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
    )
}

@Composable
private fun MilestoneStrip(
    milestones: List<StartMilestone>,
    compact: Boolean,
    showProject: Boolean,
    hiddenByKeyboard: Boolean,
    maxHeight: Dp,
    onOpen: (StartMilestone) -> Unit,
) {
    // In landscape there's little height, so only the most urgent one shows, plus "+N more".
    var expanded by remember { mutableStateOf(false) }
    // Comes back collapsed after typing.
    LaunchedEffect(hiddenByKeyboard) { if (hiddenByKeyboard) expanded = false }
    val shown = if (compact && !expanded) milestones.take(1) else milestones
    val hidden = milestones.size - shown.size
    // Collapsed, the whole strip is one tap target that expands it; individual milestones only
    // open their card once they're all visible.
    val collapsed = hidden > 0
    Surface(
        color = MaterialTheme.colorScheme.secondaryContainer,
        modifier = Modifier
            .fillMaxWidth()
            // Capped so it never crowds out the editor; scrolls if there are many.
            .heightIn(max = maxHeight)
            .then(if (collapsed) Modifier.clickable(onClickLabel = "Show all milestones") { expanded = true } else Modifier),
    ) {
        Column(
            modifier = Modifier
                .animateContentSize(tween(200))
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 12.dp, vertical = 6.dp),
            verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            shown.forEachIndexed { index, m ->
                val accent = if (m.overdue) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSecondaryContainer
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier
                        .fillMaxWidth()
                        .then(if (collapsed) Modifier else Modifier.clickable { onOpen(m) })
                        .padding(vertical = 4.dp),
                ) {
                    Icon(
                        if (m.overdue) Icons.Filled.Warning else Icons.Filled.DateRange,
                        contentDescription = if (m.overdue) "Overdue" else null,
                        tint = accent,
                        modifier = Modifier.size(18.dp),
                    )
                    Spacer(Modifier.width(8.dp))
                    Text(
                        m.label,
                        style = MaterialTheme.typography.bodyMedium,
                        fontWeight = FontWeight.Medium,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                    Text(
                        if (showProject) "${m.dueLabel} · ${m.projectName}" else m.dueLabel,
                        style = MaterialTheme.typography.labelMedium,
                        color = accent,
                        modifier = Modifier.padding(start = 8.dp),
                    )
                    if (index == 0 && collapsed) {
                        Text(
                            "+$hidden more",
                            style = MaterialTheme.typography.labelLarge,
                            color = MaterialTheme.colorScheme.primary,
                            modifier = Modifier.padding(start = 16.dp),
                        )
                    } else if (index == 0 && compact && expanded) {
                        Text(
                            "Less",
                            style = MaterialTheme.typography.labelLarge,
                            color = MaterialTheme.colorScheme.primary,
                            modifier = Modifier
                                .padding(start = 8.dp)
                                .clip(MaterialTheme.shapes.small)
                                .clickable { expanded = false }
                                .padding(horizontal = 8.dp, vertical = 2.dp),
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun QuickEntry(
    state: TextFieldState,
    onSave: () -> Unit,
    saving: Boolean,
    showDraftHint: Boolean,
    selectedProject: HolderProject?,
    projects: List<HolderProject>,
    showProjectPicker: Boolean,
    onProjectChange: (HolderProject) -> Unit,
    focusRequester: FocusRequester,
    onFocusChange: (Boolean) -> Unit,
    modifier: Modifier = Modifier,
    // Writing with little room (a phone on its side): just the text; Save is in the one bar.
    compact: Boolean = false,
    capitalizeSentences: Boolean = true,
    // While writing: undo and redo beside Save.
    showUndo: Boolean = false,
) {
    OutlinedCard(modifier = modifier) {
        Column(Modifier.fillMaxSize()) {
            // The card editor's own text field: Markdown colours, spelling suggestions and list
            // continuation, the same here as there.
            HolderMarkdownEditor(
                state = state,
                placeholder = "What are you thinking about?",
                capitalizeSentences = capitalizeSentences,
                focusRequester = focusRequester,
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .padding(horizontal = 16.dp, vertical = if (compact) 8.dp else 16.dp)
                    .onFocusChanged { onFocusChange(it.hasFocus) },
            )
            if (!compact) Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 8.dp, vertical = 4.dp),
            ) {
                if (showProjectPicker && selectedProject != null) {
                    var open by remember { mutableStateOf(false) }
                    Box {
                        AssistChip(
                            onClick = { open = true },
                            label = { Text(selectedProject.name, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                            trailingIcon = { Icon(Icons.Filled.ArrowDropDown, contentDescription = null) },
                        )
                        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                            // Home first, then the rest in the order listProjects gives them.
                            val ordered = projects.sortedByDescending { it.name == HolderNative.DEFAULT_PROJECT_NAME }
                            ordered.forEach { project ->
                                DropdownMenuItem(
                                    text = { Text(project.name) },
                                    onClick = {
                                        onProjectChange(project)
                                        open = false
                                    },
                                )
                            }
                        }
                    }
                }
                if (showDraftHint) {
                    Text(
                        "Unsaved draft",
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.tertiary,
                        modifier = Modifier.padding(start = 8.dp),
                    )
                }
                Spacer(Modifier.weight(1f))
                if (showUndo) UndoRedoButtons(state.undoState)
                TextButton(onClick = onSave, enabled = state.text.isNotBlank() && !saving && selectedProject != null) {
                    Icon(Icons.Filled.Check, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("Save card")
                }
            }
        }
    }
}

@Composable
private fun RecentCardRow(
    card: StartRecentCard,
    showProject: Boolean,
    highlighted: Boolean,
    onHighlightDone: () -> Unit,
    onClick: () -> Unit,
) {
    // A just-saved card flashes in primaryContainer, then fades back to normal.
    val flash = remember { Animatable(0f) }
    LaunchedEffect(highlighted) {
        if (highlighted) {
            flash.snapTo(1f)
            delay(600)
            flash.animateTo(0f, tween(1400))
            onHighlightDone()
        }
    }
    val edited = editedLabel(card.updatedAt)
    ListItem(
        content = { Text(card.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
        supportingContent = card.snippet.takeIf { it.isNotEmpty() }?.let { snippet ->
            { Text(snippet, maxLines = 1, overflow = TextOverflow.Ellipsis) }
        },
        trailingContent = {
            Column(horizontalAlignment = Alignment.End) {
                Text(edited, style = MaterialTheme.typography.labelSmall)
                if (showProject) {
                    Text(
                        card.projectName,
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.primary,
                    )
                }
            }
        },
        colors = ListItemDefaults.colors(
            // Transparent at rest so a themed background (Walnut) shows through, as elsewhere.
            containerColor = lerp(
                Color.Transparent,
                MaterialTheme.colorScheme.primaryContainer,
                flash.value,
            ),
        ),
        modifier = Modifier.clickable(onClick = onClick),
    )
}

/** When a card was last edited, short: "Just now", "12 min ago", "Yesterday". */
internal fun editedLabel(updatedAtSeconds: Long, now: Long = System.currentTimeMillis()): String =
    if (now - updatedAtSeconds * 1000 < DateUtils.MINUTE_IN_MILLIS) {
        "Just now"
    } else {
        DateUtils.getRelativeTimeSpanString(
            updatedAtSeconds * 1000,
            now,
            DateUtils.MINUTE_IN_MILLIS,
            DateUtils.FORMAT_ABBREV_RELATIVE,
        ).toString()
    }

/**
 * Shows [fraction] (0..1) of the content's height, sliding it up under whatever is above it and
 * fading it as it goes. Driven per frame by the keyboard's progress, not by its own timer.
 */
private fun Modifier.collapseVertically(fraction: Float): Modifier = this
    .clipToBounds()
    .graphicsLayer { alpha = fraction }
    .layout { measurable, constraints ->
        val placeable = measurable.measure(constraints.copy(minHeight = 0))
        val height = (placeable.height * fraction).roundToInt()
        layout(placeable.width, height) { placeable.place(0, height - placeable.height) }
    }

/** "2 cards changed on two devices · Review", above Recent while any are waiting. */
@Composable
private fun ConflictBanner(count: Int, onReview: () -> Unit) {
    Surface(
        color = MaterialTheme.colorScheme.tertiaryContainer,
        shape = MaterialTheme.shapes.medium,
        modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(start = 16.dp)) {
            Text(
                if (count == 1) "1 card changed on two devices" else "$count cards changed on two devices",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onTertiaryContainer,
                modifier = Modifier.weight(1f),
            )
            TextButton(onClick = onReview) { Text("Review") }
        }
    }
}
