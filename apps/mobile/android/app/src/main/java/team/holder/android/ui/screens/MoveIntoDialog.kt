package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material.icons.filled.Clear
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withContext
import team.holder.android.HolderCard
import team.holder.android.HolderCardRef
import team.holder.android.HolderNative
import team.holder.android.ui.LoadState
import team.holder.android.ui.boardPathAfterReload

@Composable
internal fun MoveIntoDialog(
    projectId: String,
    projectTitle: String,
    refreshKey: Any,
    card: HolderCard,
    onDismiss: () -> Unit,
    onMove: (HolderCardRef?) -> Unit,
) {
    var breadcrumbs by remember(projectId, card.cardId) { mutableStateOf(emptyList<Pair<String, String>>()) }
    var query by remember(projectId, card.cardId) { mutableStateOf("") }
    var sourceParent by remember(projectId, card.cardId, refreshKey) {
        mutableStateOf<LoadState<String?>>(LoadState.Loading)
    }
    val focusManager = LocalFocusManager.current
    val destination = breadcrumbs.lastOrNull()
    val search = query.trim()

    LaunchedEffect(projectId, card.cardId, refreshKey) {
        try {
            val previousTrail = breadcrumbs
            val (parentId, trail) = withContext(Dispatchers.IO) {
                val sourcePath = checkNotNull(HolderNative.cardPath(projectId, card.cardId)) {
                    "The card is no longer on the Board."
                }
                val (_, path) = boardPathAfterReload(previousTrail.lastOrNull()?.first, previousTrail) {
                    HolderNative.cardPath(projectId, it)
                }
                sourcePath.dropLast(1).lastOrNull()?.first to path.takeWhile { it.first != card.cardId }
            }
            breadcrumbs = trail
            sourceParent = LoadState.Success(parentId)
        } catch (error: CancellationException) {
            throw error
        } catch (error: Exception) {
            sourceParent = LoadState.Error(error.message ?: error::class.java.simpleName)
        }
    }

    AlertDialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(decorFitsSystemWindows = false),
        modifier = Modifier.imePadding(),
        title = { Text("Move “${card.title}” into…") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                OutlinedTextField(
                    value = query,
                    onValueChange = { query = it },
                    label = { Text("Search card titles") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth(),
                    trailingIcon = if (query.isNotEmpty()) {
                        { IconButton(onClick = { query = "" }) { Icon(Icons.Filled.Clear, "Clear search") } }
                    } else null,
                )
                when (val source = sourceParent) {
                    LoadState.Loading -> DestinationLoading()
                    is LoadState.Error -> Text(source.message)
                    is LoadState.Success -> {
                        if (search.isEmpty()) {
                            DestinationBreadcrumbs(projectTitle, breadcrumbs) { breadcrumbs = breadcrumbs.take(it) }
                        }
                        key(projectId, card.cardId, refreshKey, destination?.first, search) {
                            DestinationRows(projectId, card.cardId, breadcrumbs, search) { path ->
                                focusManager.clearFocus()
                                breadcrumbs = path
                                query = ""
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            val source = sourceParent
            TextButton(
                enabled = source is LoadState.Success && search.isEmpty() && destination?.first != source.value,
                onClick = { onMove(destination?.let { (id, title) -> HolderCardRef(id, title) }) },
            ) { Text("Move here") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun DestinationBreadcrumbs(
    projectTitle: String,
    breadcrumbs: List<Pair<String, String>>,
    onNavigate: (Int) -> Unit,
) {
    val scroll = rememberScrollState()
    LaunchedEffect(scroll.maxValue) { scroll.scrollTo(scroll.maxValue) }
    Row(Modifier.horizontalScroll(scroll), verticalAlignment = Alignment.CenterVertically) {
        if (breadcrumbs.isEmpty()) {
            Text(projectTitle)
        } else {
            TextButton(onClick = { onNavigate(0) }) { Text(projectTitle) }
            breadcrumbs.forEachIndexed { index, (_, title) ->
                Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null)
                if (index == breadcrumbs.lastIndex) {
                    Text(title)
                } else {
                    TextButton(onClick = { onNavigate(index + 1) }) { Text(title) }
                }
            }
        }
    }
}

private sealed interface DestinationPosition {
    data class Level(val cursor: String? = null) : DestinationPosition
    data class Search(val offset: Int = 0) : DestinationPosition
}

private data class DestinationPage(
    val paths: List<List<Pair<String, String>>>,
    val next: DestinationPosition?,
)

private fun loadDestinations(
    projectId: String,
    movingCardId: String,
    breadcrumbs: List<Pair<String, String>>,
    query: String,
    position: DestinationPosition,
): DestinationPage = when (position) {
    is DestinationPosition.Level -> {
        val page = HolderNative.boardLevelPage(projectId, breadcrumbs.lastOrNull()?.first, position.cursor, CARD_PAGE_SIZE)
        val paths = page.cards.filter { it.cardId != movingCardId }
            .map { breadcrumbs + (it.cardId to it.title) }
        DestinationPage(paths, page.nextCursor?.let { DestinationPosition.Level(it) })
    }
    is DestinationPosition.Search -> {
        val matches = HolderNative.searchCardTitles(projectId, query, CARD_PAGE_SIZE, position.offset)
        val paths = matches.mapNotNull { HolderNative.cardPath(projectId, it.cardId) }
            .filter { path -> path.isNotEmpty() && path.none { it.first == movingCardId } }
        val next = if (matches.size == CARD_PAGE_SIZE) DestinationPosition.Search(position.offset + matches.size) else null
        DestinationPage(paths, next)
    }
}

@Composable
private fun DestinationRows(
    projectId: String,
    movingCardId: String,
    breadcrumbs: List<Pair<String, String>>,
    query: String,
    onOpen: (List<Pair<String, String>>) -> Unit,
) {
    val listState = rememberLazyListState()
    var paths by remember { mutableStateOf(emptyList<List<Pair<String, String>>>()) }
    var next by remember {
        mutableStateOf<DestinationPosition?>(
            if (query.isEmpty()) DestinationPosition.Level() else DestinationPosition.Search(),
        )
    }
    var failure by remember { mutableStateOf<String?>(null) }
    var retry by remember { mutableStateOf(0) }

    LaunchedEffect(next, retry) {
        val position = next ?: return@LaunchedEffect
        snapshotFlow {
            val layout = listState.layoutInfo
            val lastVisible = layout.visibleItemsInfo.lastOrNull()?.index ?: -1
            // Use the layout for the newly appended rows before deciding to fetch again.
            layout.totalItemsCount == paths.size + 1 &&
                lastVisible >= layout.totalItemsCount - DESTINATION_LOAD_MORE_WITHIN
        }.first { it }
        if (position is DestinationPosition.Search && position.offset == 0) delay(300)
        try {
            val page = withContext(Dispatchers.IO) {
                loadDestinations(projectId, movingCardId, breadcrumbs, query, position)
            }
            paths = (paths + page.paths).distinctBy { it.last().first }
            next = page.next
        } catch (error: CancellationException) {
            throw error
        } catch (error: Exception) {
            failure = error.message ?: error::class.java.simpleName
        }
    }

    LazyColumn(state = listState, modifier = Modifier.heightIn(max = 400.dp)) {
        items(paths, key = { it.last().first }) { path ->
            val title = path.last().second
            ListItem(
                content = { Text(title) },
                supportingContent = if (query.isNotEmpty() && path.size > 1) {
                    { Text("in ${path.dropLast(1).joinToString(" ▸ ") { it.second }}") }
                } else null,
                trailingContent = { Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null) },
                modifier = Modifier.clickable(onClickLabel = "Open $title", onClick = { onOpen(path) }),
            )
        }
        val error = failure
        when {
            error != null -> item {
                Text("Couldn't load destinations: $error")
                TextButton(onClick = {
                    failure = null
                    retry++
                }) { Text("Retry") }
            }
            next != null -> item { DestinationLoading() }
            paths.isEmpty() -> item { Text(if (query.isEmpty()) "No cards at this level" else "No matching cards") }
        }
    }
}

@Composable
private fun DestinationLoading() {
    Box(Modifier.fillMaxWidth().padding(16.dp), contentAlignment = Alignment.Center) {
        CircularProgressIndicator()
    }
}

private const val DESTINATION_LOAD_MORE_WITHIN = 5
