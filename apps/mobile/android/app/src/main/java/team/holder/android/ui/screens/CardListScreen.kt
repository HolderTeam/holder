package team.holder.android.ui.screens

import team.holder.android.ui.LocalNetworkPermissionDialog

import team.holder.android.ui.rememberLocalNetworkPermission

import team.holder.android.sync.syncNow

import androidx.compose.material3.pulltorefresh.PullToRefreshBox

import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.List
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Clear
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.AlertDialog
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
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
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
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.CardPlacementIntent
import team.holder.android.HolderCard
import team.holder.android.HolderNative
import team.holder.android.HolderSearchResult
import team.holder.android.HolderSettings
import team.holder.android.R
import team.holder.android.ui.CardListOrder
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState
import team.holder.android.ui.MoveIntoTarget
import team.holder.android.ui.boardPathAfterReload
import team.holder.android.ui.filterMoveIntoTargets
import team.holder.android.ui.moveIntoTargets
import team.holder.android.ui.coreOrder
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
) {
    var cardsState by remember(projectId) { mutableStateOf<LoadState<List<HolderCard>>>(LoadState.Loading) }
    var query by remember(projectId) { mutableStateOf("") }
    // Null means "not searching" -- show the normal card list instead.
    var searchState by remember(projectId) { mutableStateOf<LoadState<List<HolderSearchResult>>?>(null) }
    var cardPendingDelete by remember { mutableStateOf<HolderCard?>(null) }
    var cardPendingMoveInto by remember { mutableStateOf<HolderCard?>(null) }
    var menuOpenFor by remember { mutableStateOf<String?>(null) }
    // Guards a native write (delete or a Board move) against double-tap: a second tap can reach
    // the same dialog/menu-item action before recomposition dismisses it, re-running the write.
    var isSubmitting by remember { mutableStateOf(false) }
    // Set (briefly) when a Board move-action or drag-drop fails, so the failure is surfaced the
    // same way delete failures already crash silently into the void -- rather than not at all.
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
        if (boardViewEnabled && currentParentId != null) {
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
                        val page = HolderNative.boardLevelPage(projectId, path.first, cursor, PAGE_SIZE)
                        cards = (cards + page.cards).distinctBy { it.cardId }
                        cursor = page.nextCursor
                    } while (cursor != null && cards.size < maxOf(PAGE_SIZE, showing))
                    Loaded(path, cards, cursor)
                } else {
                    // The plain list a page at a time, in core's order (issue #720).
                    var cards = emptyList<HolderCard>()
                    var cursor: String? = null
                    do {
                        val page = HolderNative.cardPage(projectId, order!!.coreOrder, cursor, PAGE_SIZE)
                        cards = (cards + page.cards).distinctBy { it.cardId }
                        cursor = page.nextCursor
                    } while (cursor != null && cards.size < maxOf(PAGE_SIZE, showing))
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
                        HolderNative.boardLevelPage(projectId, shown.parentId, cursor, PAGE_SIZE)
                    } else {
                        HolderNative.cardPage(projectId, shown.order!!.coreOrder, cursor, PAGE_SIZE)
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

    LaunchedEffect(projectId, query) {
        val trimmed = query.trim()
        if (trimmed.isEmpty()) {
            searchState = null
            return@LaunchedEffect
        }
        delay(SEARCH_DEBOUNCE_MS)
        searchState = LoadState.Loading
        searchState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.searchCards(projectId, trimmed) }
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
            TopAppBar(
                title = { Text(projectName.ifEmpty { "Cards" }) },
                navigationIcon = {
                    IconButton(onClick = { navigateUpOrBack() }) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
                actions = {
                    IconButton(
                        onClick = { scope.launch { HolderSettings.setBoardViewEnabled(context, !boardViewEnabled) } },
                    ) {
                        if (boardViewEnabled) {
                            Icon(Icons.AutoMirrored.Filled.List, contentDescription = "Switch to List view")
                        } else {
                            Icon(painterResource(R.drawable.ic_folder), contentDescription = "Switch to Board view")
                        }
                    }
                    // Board view keeps each folder's own order, so the choice is the plain list's only.
                    if (!boardViewEnabled) {
                        Box {
                            IconButton(onClick = { orderMenuOpen = true }) {
                                Icon(painterResource(R.drawable.ic_sort), contentDescription = "Order: ${listOrder.label}")
                            }
                            DropdownMenu(expanded = orderMenuOpen, onDismissRequest = { orderMenuOpen = false }) {
                                CardListOrder.entries.forEach { order ->
                                    DropdownMenuItem(
                                        text = { Text(order.label) },
                                        onClick = {
                                            orderMenuOpen = false
                                            scope.launch { HolderSettings.setCardListOrder(context, order) }
                                        },
                                        trailingIcon = if (order == listOrder) {
                                            { Icon(Icons.Filled.Check, contentDescription = null) }
                                        } else {
                                            null
                                        },
                                        modifier = Modifier.semantics { selected = order == listOrder },
                                    )
                                }
                            }
                        }
                    }
                    IconButton(onClick = onCalendarClick) {
                        Icon(Icons.Filled.DateRange, contentDescription = "Calendar")
                    }
                    IconButton(onClick = onTrashClick) {
                        Icon(Icons.Filled.Delete, contentDescription = "Trash")
                    }
                },
            )
        },
        floatingActionButton = {
            FloatingActionButton(onClick = onCreateCard) {
                Icon(Icons.Filled.Add, contentDescription = "New card")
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
                        text = projectName.ifEmpty { "Cards" },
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
                        onCreateChildCardRequested = {
                            menuOpenFor = null
                            onCreateChildCard(it)
                        },
                        onMoveIntoRequested = {
                            menuOpenFor = null
                            cardPendingMoveInto = it
                        },
                        boardViewEnabled = boardViewEnabled,
                        listOrder = listOrder,
                        currentParentId = currentParentId,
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
        AlertDialog(
            onDismissRequest = { cardPendingDelete = null },
            title = { Text("Delete \"${card.title}\"?") },
            confirmButton = {
                TextButton(onClick = {
                    if (!isSubmitting) {
                        isSubmitting = true
                        cardPendingDelete = null
                        scope.launch {
                            runCatching { withContext(Dispatchers.IO) { HolderNative.deleteCard(projectId, card.cardId) } }
                            isSubmitting = false
                            refresh()
                        }
                    }
                }) { Text("Delete") }
            },
            dismissButton = {
                TextButton(onClick = { cardPendingDelete = null }) { Text("Cancel") }
            },
        )
    }

    cardPendingMoveInto?.let { card ->
        // Every card is a possible target, so the whole project is read, but only while this
        // dialog is open.
        var targets by remember(card) { mutableStateOf<List<MoveIntoTarget>?>(null) }
        // Reloaded with the list, so a sync's changes reach an open picker.
        LaunchedEffect(card, refreshKey) {
            runCatching { withContext(Dispatchers.IO) { moveIntoTargets(card, HolderNative.listCards(projectId)) } }
                .onSuccess { targets = it }
                .onFailure {
                    if (it is CancellationException) throw it // closed before the targets loaded
                    cardPendingMoveInto = null
                    moveError = it.message ?: it::class.java.simpleName
                }
        }
        MoveIntoDialog(
            card = card,
            targets = targets,
            onDismiss = { cardPendingMoveInto = null },
            onPick = { target ->
                cardPendingMoveInto = null
                performMove(card, CardPlacementIntent.INTO, target.card.cardId, movedMessage = "Moved into ${target.card.title}")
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
private const val PAGE_SIZE = 100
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
    onCreateChildCardRequested: (HolderCard) -> Unit,
    onMoveIntoRequested: (HolderCard) -> Unit,
    boardViewEnabled: Boolean,
    listOrder: CardListOrder,
    onNearEnd: () -> Unit,
    canLoadMore: Boolean,
    listEnd: ListEnd,
    onRetryMore: () -> Unit,
    currentParentId: String?,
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
            val cards = if (boardViewEnabled) sortKeyOrderedSiblings(currentParentId, loaded) else loaded
            if (cards.isEmpty()) {
                PullableMessage { Text("No cards yet") }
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
                val dragStateHolder = remember { mutableStateOf<DragState?>(null) }
                val dropTargetHolder = remember { mutableStateOf<DropTarget?>(null) }
                val dragState by dragStateHolder
                val dropTarget by dropTargetHolder

                LazyColumn(state = lazyListState) {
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
                                val trailing: (@Composable () -> Unit)? = if (boardViewEnabled) {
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
                                        content = { Text(card.title) },
                                        supportingContent = {
                                            Text("$childCount ${if (childCount == 1) "item" else "items"}")
                                        },
                                        trailingContent = trailing,
                                        verticalAlignment = Alignment.CenterVertically,
                                        modifier = Modifier
                                            .combinedClickable(
                                                onClick = { onDrillIn(card) },
                                                onLongClick = { onLongClick(card.cardId) },
                                            )
                                            .semantics {
                                                contentDescription = "${card.title}, folder, " +
                                                    "$childCount ${if (childCount == 1) "item" else "items"}"
                                            },
                                    )
                                } else {
                                    ListItem(
                                        content = { Text(card.title) },
                                        trailingContent = trailing,
                                        verticalAlignment = Alignment.CenterVertically,
                                        modifier = Modifier.combinedClickable(
                                            onClick = { onCardClick(card.cardId, card.title) },
                                            onLongClick = { onLongClick(card.cardId) },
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
                                        text = { Text("Create Child Card") },
                                        onClick = { onCreateChildCardRequested(card) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move Into…") },
                                        onClick = { onMoveIntoRequested(card) },
                                    )
                                    DropdownMenuItem(
                                        text = { Text("Move Up a Level") },
                                        enabled = card.parentCardId != null,
                                        onClick = { onMove(card, CardPlacementIntent.UP_LEVEL, null) },
                                    )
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
                        ListEnd.None -> Unit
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

/** Board's "Move Into…": picks the card [card] goes under, from [targets] (see
 * [moveIntoTargets]), with a filter for long projects. Each row shows the target's path, so two
 * cards with one title can be told apart. Core puts the card last among the target's children. */
@Composable
private fun MoveIntoDialog(
    card: HolderCard,
    targets: List<MoveIntoTarget>?,
    onDismiss: () -> Unit,
    onPick: (MoveIntoTarget) -> Unit,
) {
    var query by rememberSaveable { mutableStateOf("") }
    val shown = remember(targets, query) { targets?.let { filterMoveIntoTargets(it, query) }.orEmpty() }
    AlertDialog(
        onDismissRequest = onDismiss,
        // Shrinks to the space above the keyboard while the filter is typed in.
        properties = DialogProperties(decorFitsSystemWindows = false),
        modifier = Modifier.imePadding(),
        title = { Text("Move “${card.title}” into…") },
        text = {
            Column {
                if (targets == null) {
                    Box(Modifier.fillMaxWidth().padding(16.dp), contentAlignment = Alignment.Center) {
                        CircularProgressIndicator()
                    }
                } else if (targets.isEmpty()) {
                    Text("There's no other card to move it into.")
                } else {
                    if (targets.size > MOVE_INTO_FILTER_FROM) {
                        OutlinedTextField(
                            value = query,
                            onValueChange = { query = it },
                            placeholder = { Text("Filter cards") },
                            singleLine = true,
                            modifier = Modifier.fillMaxWidth().padding(bottom = 8.dp),
                        )
                    }
                    if (shown.isEmpty()) Text("No matching cards")
                    LazyColumn(Modifier.heightIn(max = 400.dp)) {
                        items(shown, key = { it.card.cardId }) { target ->
                            ListItem(
                                content = { Text(target.card.title) },
                                supportingContent = if (target.path.isEmpty()) null else {
                                    { Text("in ${target.pathLabel}") }
                                },
                                modifier = Modifier.clickable { onPick(target) },
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

/** Fewer targets than this fit on screen, so the dialog shows no filter. */
private const val MOVE_INTO_FILTER_FROM = 8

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
