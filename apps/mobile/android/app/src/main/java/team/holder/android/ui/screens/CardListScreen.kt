package team.holder.android.ui.screens


import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.List
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Clear
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.pulltorefresh.PullToRefreshBox
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.CardPlacementIntent
import team.holder.android.HolderCard
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.HolderSearchResult
import team.holder.android.HolderSettings
import team.holder.android.R
import team.holder.android.sync.syncNow
import team.holder.android.ui.CardListOrder
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.HelpBox
import team.holder.android.ui.HelpState
import team.holder.android.ui.LoadState
import team.holder.android.ui.LocalNetworkPermissionDialog
import team.holder.android.ui.boardPathAfterReload
import team.holder.android.ui.coreOrder
import team.holder.android.ui.rememberHelpState
import team.holder.android.ui.rememberLocalNetworkPermission
import team.holder.android.ui.sortKeyOrderedSiblings

private const val SEARCH_DEBOUNCE_MS = 300L

@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun CardListScreen(
    projectId: String,
    projectName: String,
    refreshKey: Any,
    onCardClick: (cardId: String, title: String) -> Unit,
    onCreateCard: () -> Unit,
    onCreateChildCard: (HolderCard) -> Unit,
    onTrashClick: () -> Unit,
    onCalendarClick: () -> Unit,
    onBack: () -> Unit,
    onSwitchProject: (HolderProject) -> Unit = {},
    onAllProjects: () -> Unit = {},
    onNewProject: () -> Unit = {},
    onSyncClick: () -> Unit = {},
) {
    // Whoever opened the list may not know the project's name, as after importing it.
    val foundName by produceState(projectName, projectId, projectName) {
        value = projectName.ifEmpty {
            runCatching { withContext(Dispatchers.IO) { HolderNative.getProject(projectId) } }.getOrNull()?.name.orEmpty()
        }
    }
    val projectTitle = foundName.ifEmpty { "Cards" }
    var cardsState by remember(projectId) { mutableStateOf<LoadState<List<HolderCard>>>(LoadState.Loading) }
    var query by remember(projectId) { mutableStateOf("") }
    // Read again with the cards: a sync that brings them in reloads the list.
    val notHereYet by produceState(false, projectId, cardsState) {
        value = withContext(Dispatchers.IO) {
            runCatching { cardsNotHereYet(HolderNative.gitSyncStatus(projectId)) }.getOrDefault(false)
        }
    }
    // Null means "not searching" -- show the normal card list instead.
    var searchState by remember(projectId) { mutableStateOf<LoadState<List<HolderSearchResult>>?>(null) }
    var cardPendingDelete by remember { mutableStateOf<HolderCard?>(null) }
    var cardPendingMoveInto by remember { mutableStateOf<HolderCard?>(null) }
    var cardPendingMoveToProject by remember { mutableStateOf<HolderCard?>(null) }
    var menuOpenFor by remember { mutableStateOf<String?>(null) }
    // Guards a Board move against double-taps before recomposition dismisses the action.
    var isSubmitting by remember { mutableStateOf(false) }
    // Set when a Board move action or drag-and-drop fails.
    var moveError by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val context = LocalContext.current
    // Null until the setting is read, so the first load is the right one: a Board level, not
    // every card in the project.
    val boardViewSetting by HolderSettings.boardViewEnabled(context).collectAsState(initial = null)
    val boardViewEnabled = boardViewSetting == true
    // Null until read, like boardViewSetting: the plain list's first page is in the saved order.
    val listOrderSetting by HolderSettings.cardListOrder(context).collectAsState(initial = null)
    val listOrder = listOrderSetting ?: CardListOrder.LAST_MODIFIED
    var orderMenuOpen by remember { mutableStateOf(false) }
    var overflowOpen by remember { mutableStateOf(false) }
    // Board's Reorder mode: drag handles show, and long-press menus are off so a press on a
    // handle drags rather than opening the menu. Only meaningful on Board.
    var reorderingSetting by remember(projectId) { mutableStateOf(false) }
    val reordering = reorderingSetting && boardViewEnabled
    // "What is a Card?" starts open the first few times, then folds down to a link.
    val help = rememberHelpState("card")
    var currentParentId by remember(projectId) { mutableStateOf<String?>(null) }
    // (cardId, title) trail from the project root down to the folder currently open; root excluded.
    var breadcrumbs by remember(projectId) { mutableStateOf<List<Pair<String, String>>>(emptyList()) }
    // What cardsState holds: a Board level, or the whole project for the plain list.
    var loadedFor by remember(projectId) { mutableStateOf<CardsLoad?>(null) }
    var loadedRefreshKey by remember(projectId) { mutableStateOf<Any?>(null) }
    // The next page of the Board level or plain list; null when the last is loaded.
    var nextCursor by remember(projectId) { mutableStateOf<String?>(null) }
    var loadingMore by remember(projectId) { mutableStateOf(false) }
    // The last next-page load failed: the list ends in a retry rather than looking complete.
    var loadMoreFailed by remember(projectId) { mutableStateOf(false) }
    // What the screen should show now: compared with loadedFor.
    fun wanted() = CardsLoad(boardViewEnabled, currentParentId, if (boardViewEnabled) null else listOrder)

    fun navigateUpOrBack() {
        if (reordering) {
            reorderingSetting = false
        } else if (boardViewEnabled && currentParentId != null) {
            val popped = breadcrumbs.dropLast(1)
            breadcrumbs = popped
            currentParentId = popped.lastOrNull()?.first
        } else {
            onBack()
        }
    }

    // Toggling Board view off while mid-drill-down shouldn't leave stale scoping behind.
    LaunchedEffect(boardViewEnabled) {
        if (!boardViewEnabled) {
            currentParentId = null
            breadcrumbs = emptyList()
        }
    }

    var syncing by remember { mutableStateOf(false) }
    val localNetwork = rememberLocalNetworkPermission()
    LocalNetworkPermissionDialog(localNetwork)

    suspend fun refresh() {
        // Read live: this can run from a frame that saw an older setting.
        val board = boardViewSetting == true
        val requested = currentParentId
        val trail = breadcrumbs
        val order = if (board) null else listOrder
        // A reload keeps as many cards as were showing, so the list doesn't jump to the top.
        val showing = if (loadedFor == CardsLoad(board, requested, order)) {
            (cardsState as? LoadState.Success)?.value?.size ?: 0
        } else {
            0
        }
        val result = runCatching {
            withContext(Dispatchers.IO) {
                if (board) {
                    // Only the open level is read (issue #720). The open folder may have been
                    // moved, renamed, trashed or deleted on another device since (issue #104).
                    val path = boardPathAfterReload(requested, trail) { HolderNative.cardPath(projectId, it) }
                    // The level a page at a time, too.
                    var cards = emptyList<HolderCard>()
                    var cursor: String? = null
                    do {
                        val page = HolderNative.boardLevelPage(projectId, path.first, cursor, CARD_PAGE_SIZE)
                        cards = (cards + page.cards).distinctBy { it.cardId }
                        cursor = page.nextCursor
                    } while (cursor != null && cards.size < maxOf(CARD_PAGE_SIZE, showing))
                    Loaded(path, cards, cursor)
                } else {
                    // The plain list a page at a time, in core's order (issue #720).
                    var cards = emptyList<HolderCard>()
                    var cursor: String? = null
                    do {
                        val page = HolderNative.cardPage(projectId, order!!.coreOrder, cursor, CARD_PAGE_SIZE)
                        cards = (cards + page.cards).distinctBy { it.cardId }
                        cursor = page.nextCursor
                    } while (cursor != null && cards.size < maxOf(CARD_PAGE_SIZE, showing))
                    Loaded(null to emptyList(), cards, cursor)
                }
            }
        }
        // Left before it finished (the screen closed, or the load restarted): nothing was loaded.
        result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        // Moved elsewhere meanwhile: the load for where it is now fills the screen.
        if (board != (boardViewSetting == true) || requested != currentParentId ||
            (!board && order != listOrder)
        ) return
        result.fold(
            onSuccess = { (path, cards, cursor) ->
                if (board && (path.first != currentParentId || path.second != breadcrumbs)) {
                    currentParentId = path.first
                    breadcrumbs = path.second
                }
                loadedFor = CardsLoad(board, path.first, order)
                nextCursor = cursor
                loadMoreFailed = false
                cardsState = LoadState.Success(cards)
            },
            onFailure = {
                loadedFor = CardsLoad(board, requested, order)
                nextCursor = null
                cardsState = LoadState.Error(it.message ?: it::class.java.simpleName)
            },
        )
    }

    /** The next page of whichever list is showing, appended; ignored at the end or while one loads. */
    fun loadMore() {
        val cursor = nextCursor ?: return
        val shown = loadedFor ?: return
        if (loadingMore) return
        loadingMore = true
        loadMoreFailed = false
        scope.launch {
            val page = runCatching {
                withContext(Dispatchers.IO) {
                    if (shown.board) {
                        HolderNative.boardLevelPage(projectId, shown.parentId, cursor, CARD_PAGE_SIZE)
                    } else {
                        HolderNative.cardPage(projectId, shown.order!!.coreOrder, cursor, CARD_PAGE_SIZE)
                    }
                }
            }
            loadingMore = false
            page.exceptionOrNull()?.let { if (it is CancellationException) throw it }
            // A reload or another order replaced the list meanwhile: its own load is current.
            if (loadedFor != shown || nextCursor != cursor) return@launch
            val loaded = (cardsState as? LoadState.Success)?.value ?: return@launch
            page.onSuccess {
                cardsState = LoadState.Success((loaded + it.cards).distinctBy { card -> card.cardId })
                nextCursor = it.nextCursor
            }.onFailure { loadMoreFailed = true }
        }
    }

    LaunchedEffect(projectId, refreshKey, boardViewSetting, currentParentId, listOrderSetting) {
        if (boardViewSetting == null || listOrderSetting == null) return@LaunchedEffect
        // A reload that moved the open folder lands here again with it already loaded.
        if (refreshKey == loadedRefreshKey && loadedFor == wanted()) return@LaunchedEffect
        refresh()
        loadedRefreshKey = refreshKey
    }

    LaunchedEffect(projectId, query, refreshKey) {
        val trimmed = query.trim()
        if (trimmed.isEmpty()) {
            searchState = null
            return@LaunchedEffect
        }
        delay(SEARCH_DEBOUNCE_MS)
        searchState = LoadState.Loading
        searchState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.searchCards(projectId, trimmed, includeAttachments = true) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    // Every Board move -- menu-driven (Part A) or drag-driven (Part B) -- funnels through here:
    // one in-flight guard, one refresh-after, one place errors surface from.
    fun performMove(card: HolderCard, intent: CardPlacementIntent, targetCardId: String? = null, movedMessage: String? = null) {
        if (isSubmitting) return
        isSubmitting = true
        // On the main thread, for the toast: under a Compose test the scope can resume
        // elsewhere, and Android 12 and older refuse a toast off a Looper thread.
        scope.launch(Dispatchers.Main.immediate) {
            val result = runCatching {
                withContext(Dispatchers.IO) { HolderNative.moveCard(projectId, card.cardId, intent, targetCardId = targetCardId) }
            }
            isSubmitting = false
            result.onFailure { moveError = it.message ?: it::class.java.simpleName }
            if (result.isSuccess && movedMessage != null) Toast.makeText(context, movedMessage, Toast.LENGTH_SHORT).show()
            refresh()
        }
    }

    BackHandler(enabled = true) { navigateUpOrBack() }

    Scaffold(
        topBar = {
            if (reordering) {
                TopAppBar(
                    title = { Text("Reorder") },
                    navigationIcon = {
                        IconButton(onClick = { reorderingSetting = false }) {
                            Icon(Icons.Filled.Close, contentDescription = "Stop reordering")
                        }
                    },
                    actions = { TextButton(onClick = { reorderingSetting = false }) { Text("Done") } },
                )
            } else TopAppBar(
                title = { ProjectSwitcherTitle(projectId, projectTitle, onSwitchProject, onAllProjects, onNewProject) },
                navigationIcon = {
                    IconButton(onClick = { navigateUpOrBack() }) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
                actions = {
                    // One View menu: Board or List, then (for List) its order. The icon is the view
                    // you're in, not the one you'd switch to.
                    Box {
                        IconButton(onClick = { orderMenuOpen = true }) {
                            if (boardViewEnabled) {
                                Icon(painterResource(R.drawable.ic_folder), contentDescription = "View: Board")
                            } else {
                                Icon(Icons.AutoMirrored.Filled.List, contentDescription = "View: List, ${listOrder.label}")
                            }
                        }
                        DropdownMenu(expanded = orderMenuOpen, onDismissRequest = { orderMenuOpen = false }) {
                            ViewMenuItem("Board", "Folders, in your own order", boardViewEnabled) {
                                orderMenuOpen = false
                                scope.launch { HolderSettings.setBoardViewEnabled(context, true) }
                            }
                            ViewMenuItem("List", "Every card", !boardViewEnabled) {
                                orderMenuOpen = false
                                scope.launch { HolderSettings.setBoardViewEnabled(context, false) }
                            }
                            if (boardViewEnabled) {
                                HorizontalDivider()
                                DropdownMenuItem(
                                    text = { Text("Reorder board") },
                                    leadingIcon = { Icon(painterResource(R.drawable.ic_drag_handle), contentDescription = null) },
                                    onClick = {
                                        orderMenuOpen = false
                                        reorderingSetting = true
                                    },
                                )
                            }
                            // Board keeps each folder's own order, so the choice is the plain list's only.
                            if (!boardViewEnabled) {
                                HorizontalDivider()
                                Text(
                                    "Order",
                                    style = MaterialTheme.typography.labelMedium,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                                )
                                CardListOrder.entries.forEach { order ->
                                    ViewMenuItem(order.label, null, order == listOrder) {
                                        orderMenuOpen = false
                                        scope.launch { HolderSettings.setCardListOrder(context, order) }
                                    }
                                }
                            }
                        }
                    }
                    IconButton(onClick = onCalendarClick) {
                        Icon(Icons.Filled.DateRange, contentDescription = "Calendar")
                    }
                    Box {
                        IconButton(onClick = { overflowOpen = true }) {
                            Icon(Icons.Filled.MoreVert, contentDescription = "More options")
                        }
                        DropdownMenu(expanded = overflowOpen, onDismissRequest = { overflowOpen = false }) {
                            DropdownMenuItem(
                                text = { Text("Trash") },
                                leadingIcon = { Icon(Icons.Filled.Delete, contentDescription = null) },
                                onClick = {
                                    overflowOpen = false
                                    onTrashClick()
                                },
                            )
                        }
                    }
                },
            )
        },
        floatingActionButton = {
            if (!reordering) {
                FloatingActionButton(onClick = onCreateCard) {
                    Icon(Icons.Filled.Edit, contentDescription = "Write a card")
                }
            }
        },
    ) { innerPadding ->
        Column(modifier = Modifier.fillMaxSize().padding(innerPadding)) {
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                placeholder = { Text("Search cards") },
                leadingIcon = { Icon(Icons.Filled.Search, contentDescription = null) },
                trailingIcon = {
                    if (query.isNotEmpty()) {
                        IconButton(onClick = { query = "" }) {
                            Icon(Icons.Filled.Clear, contentDescription = "Clear search")
                        }
                    }
                },
                singleLine = true,
                modifier = Modifier.fillMaxWidth().padding(12.dp),
            )

            if (boardViewEnabled && breadcrumbs.isNotEmpty() && searchState == null) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .horizontalScroll(rememberScrollState())
                        .padding(horizontal = 12.dp, vertical = 4.dp),
                ) {
                    Text(
                        text = projectTitle,
                        modifier = Modifier.clickable {
                            breadcrumbs = emptyList()
                            currentParentId = null
                        },
                    )
                    breadcrumbs.forEachIndexed { index, (cardId, title) ->
                        Text(" ▸ ")
                        Text(
                            text = title,
                            modifier = if (index == breadcrumbs.lastIndex) {
                                Modifier
                            } else {
                                Modifier.clickable {
                                    breadcrumbs = breadcrumbs.take(index + 1)
                                    currentParentId = cardId
                                }
                            },
                        )
                    }
                }
            }

            if (reordering) {
                Text(
                    "Drag ≡ to move a card. Drop it on another card to put it inside.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
                )
            }
            // Pulling the list down syncs this project now.
            PullToRefreshBox(
                isRefreshing = syncing,
                onRefresh = {
                    syncing = true
                    scope.launch {
                        val project = runCatching { withContext(Dispatchers.IO) { HolderNative.getProject(projectId) } }.getOrNull()
                        val blocked = project?.let { syncNow(listOf(it), localNetwork) }
                        refresh()
                        syncing = false
                        blocked?.let { Toast.makeText(context, it, Toast.LENGTH_LONG).show() }
                    }
                },
                modifier = Modifier.weight(1f),
            ) {
                val search = searchState
                if (search != null) {
                    SearchResultsList(search, onCardClick)
                } else {
                    CardListBody(
                        state = if (loadedFor == wanted()) cardsState else LoadState.Loading,
                        onNearEnd = { if (!loadMoreFailed) loadMore() },
                        // Whether a next page could load now; the observer rechecks when this turns
                        // true, as after a refresh clears a failure, even if nothing scrolled.
                        canLoadMore = nextCursor != null && !loadingMore && !loadMoreFailed,
                        // The list's end: loading, failed with a retry, or nothing.
                        listEnd = when {
                            nextCursor == null -> ListEnd.None
                            loadMoreFailed -> ListEnd.Failed
                            else -> ListEnd.More
                        },
                        onRetryMore = { loadMore() },
                        menuOpenFor = menuOpenFor,
                        onCardClick = onCardClick,
                        onLongClick = { menuOpenFor = it },
                        onDismissMenu = { menuOpenFor = null },
                        onDeleteRequested = {
                            menuOpenFor = null
                            cardPendingDelete = it
                        },
                        onMoveToProjectRequested = {
                            menuOpenFor = null
                            cardPendingMoveToProject = it
                        },
                        onCreateChildCardRequested = {
                            menuOpenFor = null
                            onCreateChildCard(it)
                        },
                        onMoveIntoRequested = {
                            menuOpenFor = null
                            cardPendingMoveInto = it
                        },
                        boardViewEnabled = boardViewEnabled,
                        reordering = reordering,
                        onReorderRequested = {
                            menuOpenFor = null
                            reorderingSetting = true
                        },
                        help = help,
                        // At the top level only: a new card goes there, not into the open folder.
                        onWriteFirstCard = onCreateCard.takeIf { breadcrumbs.isEmpty() },
                        onGetCards = onSyncClick.takeIf { notHereYet },
                        listOrder = listOrder,
                        projectTitle = projectTitle,
                        breadcrumbs = breadcrumbs,
                        onDrillIn = { card ->
                            breadcrumbs = breadcrumbs + (card.cardId to card.title)
                            currentParentId = card.cardId
                        },
                        onMove = { card, intent, targetCardId ->
                            menuOpenFor = null
                            performMove(card, intent, targetCardId)
                        },
                    )
                }
            }
        }
    }

    cardPendingDelete?.let { card ->
        TrashCardDialog(
            projectId = projectId,
            cardId = card.cardId,
            cardTitle = card.title,
            onDismiss = { cardPendingDelete = null },
            onTrashed = {
                cardPendingDelete = null
                scope.launch { refresh() }
            },
        )
    }

    cardPendingMoveToProject?.let { card ->
        MoveToProjectDialog(
            projectId = projectId,
            cardId = card.cardId,
            cardTitle = card.title,
            onDismiss = { cardPendingMoveToProject = null },
            onMoved = {
                cardPendingMoveToProject = null
                scope.launch { refresh() }
            },
        )
    }

    cardPendingMoveInto?.let { card ->
        MoveIntoDialog(
            projectId = projectId,
            projectTitle = projectTitle,
            refreshKey = refreshKey,
            card = card,
            onDismiss = { cardPendingMoveInto = null },
            onMove = { target ->
                cardPendingMoveInto = null
                if (target == null) {
                    performMove(card, CardPlacementIntent.TO_PROJECT_ROOT, movedMessage = "Moved to $projectTitle")
                } else {
                    performMove(card, CardPlacementIntent.INTO, target.cardId, movedMessage = "Moved into ${target.title}")
                }
            },
        )
    }

    moveError?.let { message ->
        AlertDialog(
            onDismissRequest = { moveError = null },
            title = { Text("Couldn't move card") },
            text = { Text(message) },
            confirmButton = {
                TextButton(onClick = { moveError = null }) { Text("OK") }
            },
        )
    }
}

/** In-progress drag: which card, and how far the pointer has moved from where the drag started
 * (in the enclosing LazyColumn's own coordinate space -- see [DragHandle]'s onDragStart, which
 * seeds [startTop]/[startHeight] from that card's own [LazyListState] layout info). Approximates
 * the pointer's absolute Y as the row's original vertical center plus the accumulated drag delta,
 * rather than tracking the handle's exact touch point within the row -- close enough at this
 * feature's 25%/75% drop-zone granularity, and far simpler than reconciling the handle's local
 * touch coordinates with the row's. */
private data class DragState(
    val cardId: String,
    val startTop: Float,
    val startHeight: Float,
    val offsetY: Float = 0f,
)

private enum class DropPosition { BEFORE, AFTER, INTO }

/** What the card list has loaded: one Board level ([board], under [parentId]; null for the top
 * level), or every card for the plain list. */
private data class CardsLoad(val board: Boolean, val parentId: String?, val order: CardListOrder? = null)

/** What a load read: the Board's folder path, the cards, and the plain list's next page. */
private data class Loaded(
    val path: Pair<String?, List<Pair<String, String>>>,
    val cards: List<HolderCard>,
    val cursor: String?,
)

/** What follows the list's last loaded card. */
private enum class ListEnd { None, More, Failed }

/** Cards per page, Board level or plain list, and how close to the end the next page loads. */
internal const val CARD_PAGE_SIZE = 100
private const val LOAD_MORE_WITHIN = 20

private data class DropTarget(val cardId: String, val position: DropPosition)

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun CardListBody(
    state: LoadState<List<HolderCard>>,
    menuOpenFor: String?,
    onCardClick: (cardId: String, title: String) -> Unit,
    onLongClick: (String) -> Unit,
    onDismissMenu: () -> Unit,
    onDeleteRequested: (HolderCard) -> Unit,
    onMoveToProjectRequested: (HolderCard) -> Unit,
    onCreateChildCardRequested: (HolderCard) -> Unit,
    onMoveIntoRequested: (HolderCard) -> Unit,
    boardViewEnabled: Boolean,
    reordering: Boolean,
    onReorderRequested: () -> Unit,
    help: HelpState,
    onWriteFirstCard: (() -> Unit)?,
    onGetCards: (() -> Unit)?,
    listOrder: CardListOrder,
    onNearEnd: () -> Unit,
    canLoadMore: Boolean,
    listEnd: ListEnd,
    onRetryMore: () -> Unit,
    projectTitle: String,
    breadcrumbs: List<Pair<String, String>>,
    onDrillIn: (HolderCard) -> Unit,
    onMove: (card: HolderCard, intent: CardPlacementIntent, targetCardId: String?) -> Unit,
) {
    when (state) {
        is LoadState.Loading -> CenteredMessage { CircularProgressIndicator() }
        is LoadState.Error -> PullableMessage { Text("Failed to load cards: ${state.message}") }
        is LoadState.Success -> {
            val loaded = state.value
            // On Board, state holds just the open level, already in sibling order.
            // The plain list arrives in its order from core, a page at a time.
            val parent = breadcrumbs.lastOrNull()
            val cards = if (boardViewEnabled) sortKeyOrderedSiblings(parent?.first, loaded) else loaded
            if (cards.isEmpty()) {
                PullableMessage {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                        modifier = Modifier.padding(horizontal = 12.dp),
                    ) {
                        Text(if (onGetCards != null) "This project's cards aren't here yet" else "No cards yet")
                        if (onGetCards != null) {
                            Button(onClick = onGetCards) { Text("Get the cards") }
                        } else if (onWriteFirstCard != null) {
                            Button(onClick = onWriteFirstCard) { Text("Write your first card") }
                        }
                        HelpBox(help, "What is a Card?", CARD_HELP)
                    }
                }
            } else {
                val lazyListState = rememberLazyListState()
                // The next page loads as the end comes into view.
                val currentOnNearEnd by rememberUpdatedState(onNearEnd)
                LaunchedEffect(lazyListState, cards.size, canLoadMore) {
                    if (!canLoadMore) return@LaunchedEffect
                    snapshotFlow { lazyListState.layoutInfo.visibleItemsInfo.lastOrNull()?.index ?: 0 }
                        .collect { last -> if (last >= cards.size - LOAD_MORE_WITHIN) currentOnNearEnd() }
                }
                // Hoisted above the per-row `items` scope: the row currently being dragged and
                // the row currently under the pointer are two different composable instances, so
                // both need to read the same state to render (dim the dragged row, highlight the
                // hovered one).
                // Each card's one-line preview, by ID and edit time, read only for rows that are
                // shown: a long project isn't read in full just to list it.
                val snippets = remember { mutableMapOf<String, String>() }
                val dragStateHolder = remember { mutableStateOf<DragState?>(null) }
                val dropTargetHolder = remember { mutableStateOf<DropTarget?>(null) }
                val dragState by dragStateHolder
                val dropTarget by dropTargetHolder

                // Room at the end so the New card button never covers the last row or the help.
                LazyColumn(state = lazyListState, contentPadding = PaddingValues(bottom = 88.dp)) {
                    items(cards, key = { it.cardId }) { card ->
                        val childCount = if (boardViewEnabled) card.childCount ?: 0 else 0
                        val isDragging = dragState?.cardId == card.cardId
                        val rowDropTarget = dropTarget?.takeIf { it.cardId == card.cardId }

                        Box {
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .testTag("cardRow_${card.cardId}")
                                    .graphicsLayer(alpha = if (isDragging) 0.6f else 1f)
                                    .let { m ->
                                        if (rowDropTarget?.position == DropPosition.INTO) {
                                            m.background(MaterialTheme.colorScheme.primaryContainer)
                                        } else {
                                            m
                                        }
                                    },
                            ) {
                                if (rowDropTarget?.position == DropPosition.BEFORE) {
                                    Box(
                                        Modifier
                                            .fillMaxWidth()
                                            .height(2.dp)
                                            .background(MaterialTheme.colorScheme.primary),
                                    )
                                }

                                // The rows keep their content vertically centred, as before Material 3
                                // 1.5 (whose default tops it on taller rows): DragHandle takes the
                                // finger to be at the middle of its row when it works out the drop.
                                val trailing: (@Composable () -> Unit)? = if (reordering) {
                                    {
                                        DragHandle(
                                            card = card,
                                            lazyListState = lazyListState,
                                            dragStateHolder = dragStateHolder,
                                            dropTargetHolder = dropTargetHolder,
                                            onMove = onMove,
                                        )
                                    }
                                } else {
                                    null
                                }

                                if (childCount > 0) {
                                    ListItem(
                                        leadingContent = { Icon(painterResource(R.drawable.ic_folder), contentDescription = null) },
                                        content = { Text(card.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                                        supportingContent = {
                                            Text("$childCount ${if (childCount == 1) "item" else "items"}")
                                        },
                                        trailingContent = trailing,
                                        verticalAlignment = Alignment.CenterVertically,
                                        modifier = Modifier
                                            .combinedClickable(
                                                onClick = { onDrillIn(card) },
                                                onLongClick = { if (!reordering) onLongClick(card.cardId) },
                                            )
                                            .semantics {
                                                contentDescription = "${card.title}, folder, " +
                                                    "$childCount ${if (childCount == 1) "item" else "items"}"
                                            },
                                    )
                                } else {
                                    val snippetKey = "${card.cardId}@${card.updatedAt}"
                                    val snippet by produceState(snippets[snippetKey], snippetKey) {
                                        if (value == null) {
                                            value = withContext(Dispatchers.IO) {
                                                runCatching { cardSnippet(HolderNative.getCardContent(card.projectId, card.cardId), card.title) }
                                                    .getOrDefault("")
                                            }.also { snippets[snippetKey] = it }
                                        }
                                    }
                                    ListItem(
                                        content = { Text(card.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                                        // Always a second line, blank until the preview is read (or
                                        // when there's none), so rows don't change height as it arrives.
                                        supportingContent = {
                                            Text(snippet.orEmpty(), maxLines = 1, overflow = TextOverflow.Ellipsis)
                                        },
                                        trailingContent = {
                                            Row(verticalAlignment = Alignment.CenterVertically) {
                                                Text(editedLabel(card.updatedAt), style = MaterialTheme.typography.labelSmall)
                                                trailing?.invoke()
                                            }
                                        },
                                        verticalAlignment = Alignment.CenterVertically,
                                        modifier = Modifier.combinedClickable(
                                            onClick = { onCardClick(card.cardId, card.title) },
                                            onLongClick = { if (!reordering) onLongClick(card.cardId) },
                                        ),
                                    )
                                }

                                if (rowDropTarget?.position == DropPosition.AFTER) {
                                    Box(
                                        Modifier
                                            .fillMaxWidth()
                                            .height(2.dp)
                                            .background(MaterialTheme.colorScheme.primary),
                                    )
                                }
                            }
                            DropdownMenu(
                                expanded = menuOpenFor == card.cardId,
                                onDismissRequest = onDismissMenu,
                            ) {
                                if (boardViewEnabled) {
                                    DropdownMenuItem(
                                        text = { Text("Reorder") },
                                        onClick = onReorderRequested,
                                    )
                                    HorizontalDivider()
                                    DropdownMenuItem(
                                        text = { Text("Create Child Card") },
                                        onClick = { onCreateChildCardRequested(card) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move Into…") },
                                        onClick = { onMoveIntoRequested(card) },
                                    )
                                    if (parent != null) {
                                        DropdownMenuItem(
                                            text = { Text("Move Out of \"${parent.second}\"") },
                                            onClick = { onMove(card, CardPlacementIntent.UP_LEVEL, null) },
                                        )
                                    }
                                    if (breadcrumbs.size >= 2) {
                                        DropdownMenuItem(
                                            text = { Text("Move to \"$projectTitle\"") },
                                            onClick = { onMove(card, CardPlacementIntent.TO_PROJECT_ROOT, null) },
                                        )
                                    }
                                    DropdownMenuItem(
                                        text = { Text("Move Up") },
                                        onClick = { onMove(card, CardPlacementIntent.LEFT, null) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move Down") },
                                        onClick = { onMove(card, CardPlacementIntent.RIGHT, null) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move to Top") },
                                        onClick = { onMove(card, CardPlacementIntent.TO_START, null) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move to Bottom") },
                                        onClick = { onMove(card, CardPlacementIntent.TO_END, null) },
                                    )
                                    HorizontalDivider()
                                }
                                DropdownMenuItem(
                                    text = { Text("Move to another project…") },
                                    onClick = { onMoveToProjectRequested(card) },
                                )
                                DropdownMenuItem(
                                    text = { Text("Delete") },
                                    onClick = { onDeleteRequested(card) },
                                )
                            }
                        }
                    }
                    when (listEnd) {
                        ListEnd.More -> item(key = "list-end") {
                            Box(Modifier.fillMaxWidth().padding(16.dp), contentAlignment = Alignment.Center) {
                                CircularProgressIndicator(Modifier.size(24.dp))
                            }
                        }
                        ListEnd.Failed -> item(key = "list-end") {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
                            ) {
                                Text("Couldn't load more", modifier = Modifier.weight(1f))
                                TextButton(onClick = onRetryMore) { Text("Retry") }
                            }
                        }
                        // Once every card is shown, "What is a Card?" at the end, out of their way.
                        ListEnd.None -> item(key = "card-help") {
                            HelpBox(help, "What is a Card?", CARD_HELP, Modifier.padding(horizontal = 12.dp, vertical = 12.dp))
                        }
                    }
                }
            }
        }
    }
}

/** Board mode's drag-to-reorder trigger. A dedicated handle rather than the row's own long-press
 * (which already opens [DropdownMenu] everywhere in this app) -- see flowboard.md Phase 2. Drag
 * starts immediately on touch-down-and-move (no long-press-first) since the handle is already a
 * small, separate touch target from the row's tap/long-press regions, so there's no ambiguous
 * gesture to disambiguate the way there would be on the row itself.
 *
 * Resolves the drop by finding which visible row the pointer ends up over (via [lazyListState]'s
 * layout info) and which third of that row's height it's in: top ~25% -> before, bottom ~25% ->
 * after, middle ~50% -> into (reparent) -- flowboard.md's own 25%/75% split, read against
 * vertical position instead of desktop's horizontal grid thirds. */
@Composable
private fun DragHandle(
    card: HolderCard,
    lazyListState: LazyListState,
    dragStateHolder: MutableState<DragState?>,
    dropTargetHolder: MutableState<DropTarget?>,
    onMove: (card: HolderCard, intent: CardPlacementIntent, targetCardId: String?) -> Unit,
) {
    Icon(
        painter = painterResource(R.drawable.ic_drag_handle),
        contentDescription = "Reorder ${card.title}",
        modifier = Modifier
            .padding(8.dp)
            .pointerInput(card.cardId) {
                detectDragGestures(
                    onDragStart = {
                        val info = lazyListState.layoutInfo.visibleItemsInfo.find { it.key == card.cardId }
                        dragStateHolder.value = if (info != null) {
                            DragState(cardId = card.cardId, startTop = info.offset.toFloat(), startHeight = info.size.toFloat())
                        } else {
                            null
                        }
                        dropTargetHolder.value = null
                    },
                    onDrag = { change, dragAmount ->
                        change.consume()
                        val current = dragStateHolder.value ?: return@detectDragGestures
                        val updated = current.copy(offsetY = current.offsetY + dragAmount.y)
                        dragStateHolder.value = updated

                        val pointerY = updated.startTop + (updated.startHeight / 2f) + updated.offsetY
                        val hovered = lazyListState.layoutInfo.visibleItemsInfo.find { info ->
                            pointerY >= info.offset && pointerY < info.offset + info.size
                        }
                        dropTargetHolder.value = if (hovered != null && hovered.key != card.cardId) {
                            val fraction = (pointerY - hovered.offset) / hovered.size.toFloat()
                            val position = when {
                                fraction < 0.25f -> DropPosition.BEFORE
                                fraction > 0.75f -> DropPosition.AFTER
                                else -> DropPosition.INTO
                            }
                            DropTarget(cardId = hovered.key as String, position = position)
                        } else {
                            null
                        }
                    },
                    onDragEnd = {
                        val target = dropTargetHolder.value
                        dragStateHolder.value = null
                        dropTargetHolder.value = null
                        if (target != null && target.cardId != card.cardId) {
                            val intent = when (target.position) {
                                DropPosition.BEFORE -> CardPlacementIntent.BEFORE
                                DropPosition.AFTER -> CardPlacementIntent.AFTER
                                DropPosition.INTO -> CardPlacementIntent.INTO
                            }
                            onMove(card, intent, target.cardId)
                        }
                    },
                    onDragCancel = {
                        dragStateHolder.value = null
                        dropTargetHolder.value = null
                    },
                )
            },
    )
}

@Composable
private fun SearchResultsList(
    state: LoadState<List<HolderSearchResult>>,
    onResultClick: (cardId: String, title: String) -> Unit,
) {
    when (state) {
        is LoadState.Loading -> CenteredMessage { CircularProgressIndicator() }
        is LoadState.Error -> CenteredMessage { Text("Search failed: ${state.message}") }
        is LoadState.Success -> {
            if (state.value.isEmpty()) {
                CenteredMessage { Text("No matching cards") }
            } else {
                LazyColumn {
                    items(state.value, key = { it.cardId }) { result ->
                        ListItem(
                            content = { Text(result.title) },
                            supportingContent = { Text(result.snippet) },
                            modifier = Modifier.combinedClickable(
                                onClick = { onResultClick(result.cardId, result.title) },
                                onLongClick = {},
                            ),
                        )
                    }
                }
            }
        }
    }
}

/** A message where the card list would be, that pull to refresh can still be pulled from: it
 * needs something scrollable under the gesture. */
@Composable
private fun PullableMessage(content: @Composable () -> Unit) {
    LazyColumn(modifier = Modifier.fillMaxSize()) {
        item {
            Box(modifier = Modifier.fillParentMaxSize(), contentAlignment = Alignment.Center) { content() }
        }
    }
}


/**
 * The project's name in the top bar, which opens a list of projects to switch to, with All
 * projects and New project at the bottom. With only one project, the start screen comes straight here rather than
 * through the project list, so this is also the way to the list from here.
 */
@Composable
private fun ProjectSwitcherTitle(
    projectId: String,
    title: String,
    onSwitchProject: (HolderProject) -> Unit,
    onAllProjects: () -> Unit,
    onNewProject: () -> Unit,
) {
    var open by remember { mutableStateOf(false) }
    var projects by remember { mutableStateOf<List<HolderProject>>(emptyList()) }
    LaunchedEffect(open) {
        if (open) projects = runCatching { withContext(Dispatchers.IO) { HolderNative.listProjects() } }.getOrDefault(projects)
    }
    Box {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.clickable(onClickLabel = "Switch project") { open = true },
        ) {
            Text(title, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
            Icon(Icons.Filled.ArrowDropDown, contentDescription = null)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            projects.forEach { project ->
                val current = project.projectId == projectId
                DropdownMenuItem(
                    text = { Text(project.name, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                    leadingIcon = {
                        if (current) Icon(Icons.Filled.Check, contentDescription = "Current project")
                        else Spacer(Modifier.width(24.dp))
                    },
                    onClick = {
                        open = false
                        if (!current) onSwitchProject(project)
                    },
                )
            }
            if (projects.isNotEmpty()) HorizontalDivider()
            DropdownMenuItem(
                text = { Text("All projects") },
                onClick = {
                    open = false
                    onAllProjects()
                },
            )
            DropdownMenuItem(
                text = { Text("New project…") },
                onClick = {
                    open = false
                    onNewProject()
                },
            )
        }
    }
}


/** A choice in the View menu, ticked when it's the current one. */
@Composable
private fun ViewMenuItem(label: String, detail: String?, chosen: Boolean, onClick: () -> Unit) {
    DropdownMenuItem(
        text = {
            Column {
                Text(label)
                if (detail != null) {
                    Text(detail, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
        },
        onClick = onClick,
        leadingIcon = {
            if (chosen) Icon(Icons.Filled.Check, contentDescription = null) else Spacer(Modifier.width(24.dp))
        },
        modifier = Modifier.semantics { selected = chosen },
    )
}


/** "What is a Card?" */
private val CARD_HELP = listOf(
    "A card holds one thing worth keeping: a note, an idea, a recipe, a document or a photo. Write as " +
        "much or as little as you like. The first line becomes its title.",
    "Cards can hold other cards, like folders, so related things stay together. Board shows them that " +
        "way, in your own order. List shows every card at once.",
    "Don't worry about organising everything up front. Tags, links between cards and dates help you " +
        "find things later, and search looks inside every card.",
)
