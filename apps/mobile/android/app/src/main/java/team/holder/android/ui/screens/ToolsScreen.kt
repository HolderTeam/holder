package team.holder.android.ui.screens

import android.text.format.DateUtils
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material3.AssistChip
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.InputChip
import androidx.compose.material3.InputChipDefaults
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.time.Instant
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCard
import team.holder.android.HolderCardLinks
import team.holder.android.HolderMilestone
import team.holder.android.HolderNative
import team.holder.android.HolderCardNeighbours
import team.holder.android.HolderOutgoingLink
import team.holder.android.R
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState
import team.holder.android.ui.cardSequenceLinks
import team.holder.android.ui.markdown.ResourceAttachmentKind
import team.holder.android.ui.markdown.ResourceImage
import team.holder.android.ui.markdown.rememberResourceAttachmentKind
import team.holder.android.ui.CardTags
import team.holder.android.OnDeviceMlKit
import team.holder.android.rememberOnDeviceMlKitLauncher
import team.holder.android.language.LanguageIdentificationDialog
import team.holder.android.language.cardProse
import androidx.compose.material3.TextButton
import androidx.compose.ui.platform.LocalContext
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.saveable.rememberSaveable

/**
 * The card inspector/dashboard: where a card stops being a note and becomes an object in
 * Holder's knowledge system. Each row below is a *summary*, not a bare count -- the point of
 * this screen is to show the interesting information at a glance, not hide it behind a chevron.
 * Tapping a row's header/chevron area opens the full screen for that concern (the relationship
 * editor, resource list, calendar, or history timeline); tapping an individual named connection
 * jumps straight to that card instead, preserving Holder's existing graph-navigation feel.
 *
 * The bottom bar (Connections, Milestones, Resources) is the permanent way in to each concern,
 * so a tile only renders -- header included -- when it actually has something to show; an empty
 * section would just repeat what the bar already offers. Connections leads the bar, reflecting
 * a deliberate bias toward cards being linked rather than islands.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ToolsScreen(
    cardId: String,
    projectId: String,
    cardTitle: String,
    refreshKey: Any,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
    onConnectionsClick: () -> Unit,
    onResourcesClick: () -> Unit,
    onMilestonesClick: () -> Unit,
    onHistoryClick: () -> Unit,
    onTagClick: (String) -> Unit,
    onBack: () -> Unit,
) {
    // This card and the four around it, not every card in the project (issue #720).
    var card by remember(cardId) { mutableStateOf<HolderCard?>(null) }
    var neighbours by remember(cardId) { mutableStateOf<HolderCardNeighbours?>(null) }
    var linksState by remember(cardId) { mutableStateOf<LoadState<HolderCardLinks>>(LoadState.Loading) }
    var milestones by remember(cardId) { mutableStateOf<List<HolderMilestone>>(emptyList()) }
    var historySummary by remember(cardId) { mutableStateOf<HistorySummary?>(null) }
    val snackbarHostState = remember { SnackbarHostState() }
    val context = LocalContext.current
    val mlKitAllowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    // Saveable so rotation keeps the result dialog open; identifying again is quick.
    var identifying by rememberSaveable(cardId) { mutableStateOf(false) }
    val identifyLanguage = rememberOnDeviceMlKitLauncher { identifying = true }
    LaunchedEffect(mlKitAllowed) { if (mlKitAllowed == false) identifying = false }
    var content by remember(cardId, refreshKey) { mutableStateOf<String?>(null) }
    LaunchedEffect(cardId, projectId, refreshKey) {
        content = runCatching { withContext(Dispatchers.IO) { HolderNative.getCardContent(projectId, cardId) } }.getOrNull()
    }
    val scope = rememberCoroutineScope()

    LaunchedEffect(cardId, projectId, refreshKey) {
        val loaded = runCatching { withContext(Dispatchers.IO) { HolderNative.getCard(projectId, cardId) } }
        loaded.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        card = loaded.getOrNull()
        val around = runCatching { withContext(Dispatchers.IO) { HolderNative.cardNeighbours(projectId, cardId) } }
        around.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        neighbours = around.getOrNull()
    }
    LaunchedEffect(cardId, refreshKey) {
        linksState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }
    LaunchedEffect(cardId, refreshKey) {
        milestones = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardMilestones(projectId, cardId) }
        }.getOrDefault(emptyList())
    }
    LaunchedEffect(cardId, projectId, refreshKey) {
        historySummary = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardHistory(projectId, cardId) }
        }.getOrNull()?.let { page ->
            HistorySummary(
                versionCount = page.entries.sumOf { it.commitCount },
                hasMore = page.nextCursor != null,
                lastEditedAt = page.entries.firstOrNull()?.endedAt,
            )
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(cardTitle.ifEmpty { "Card" }, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        Text(
                            "Details",
                            style = MaterialTheme.typography.labelMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
        snackbarHost = { SnackbarHost(snackbarHostState) },
        bottomBar = {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(MaterialTheme.colorScheme.surfaceContainer)
                    .navigationBarsPadding()
                    .padding(horizontal = 4.dp, vertical = 2.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceEvenly,
            ) {
                ToolsBarButton(
                    icon = { Icon(painterResource(R.drawable.ic_link), contentDescription = "Connections") },
                    label = "Connections",
                    onClick = onConnectionsClick,
                )
                ToolsBarButton(
                    icon = { Icon(Icons.Filled.DateRange, contentDescription = "Milestones") },
                    label = "Milestones",
                    onClick = onMilestonesClick,
                )
                ToolsBarButton(
                    icon = { Icon(painterResource(R.drawable.ic_file), contentDescription = "Attachments") },
                    label = "Attachments",
                    onClick = onResourcesClick,
                )
            }
        },
    ) { innerPadding ->
        val connectionsSummary = (linksState as? LoadState.Success)?.let {
            connectionsSummary(it.value, neighbours)
        }
        val resourceAttachments = (linksState as? LoadState.Success)?.value?.outgoing
            ?.filter { it.toType == "resource" && it.kind == "attachment" }

        LazyColumn(modifier = Modifier.padding(innerPadding)) {
            card?.let { card ->
                item { CardVitalsLine(card, historySummary, onClick = onHistoryClick) }
            }

            item {
                CardTags(
                    projectId = projectId,
                    cardId = cardId,
                    refreshKey = refreshKey,
                    onTagClick = onTagClick,
                    onMessage = { scope.launch { snackbarHostState.showSnackbar(it) } },
                    modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
                )
            }
            // Moved here from the card's menu: a detail about the card, not something done often.
            if (mlKitAllowed != false) {
                item {
                    TextButton(
                        onClick = { identifyLanguage(cardId) },
                        modifier = Modifier.padding(horizontal = 8.dp),
                    ) {
                        Text("Identify language")
                    }
                }
            }

            val connectionsVisible = when (linksState) {
                is LoadState.Loading, is LoadState.Error -> true
                is LoadState.Success -> connectionsSummary?.isEmpty == false
            }
            if (connectionsVisible) {
                item {
                    ToolTile(title = "Connections", onClick = onConnectionsClick) {
                        when (val state = linksState) {
                            is LoadState.Loading -> LoadingLine()
                            is LoadState.Error -> ErrorLine("Couldn't load connections: ${state.message}")
                            is LoadState.Success -> ConnectionsTileBody(
                                summary = requireNotNull(connectionsSummary),
                                onNavigateToCard = onNavigateToCard,
                            )
                        }
                    }
                }
            }

            if (milestones.isNotEmpty()) {
                item {
                    ToolTile(title = "Milestones", onClick = onMilestonesClick) {
                        MilestonesTileBody(milestones)
                    }
                }
            }

            // On error, the failure is already surfaced by the Connections tile above -- no
            // need for a second error line here, so the tile just stays hidden.
            val resourcesVisible = linksState is LoadState.Loading || !resourceAttachments.isNullOrEmpty()
            if (resourcesVisible) {
                item {
                    ToolTile(title = "Attachments", onClick = onResourcesClick) {
                        when (linksState) {
                            is LoadState.Loading -> LoadingLine()
                            else -> ResourcesTileBody(projectId, requireNotNull(resourceAttachments))
                        }
                    }
                }
            }
        }
    }

    IdentifyLanguageResult(identifying, mlKitAllowed, content) { identifying = false }
}

@Composable
private fun IdentifyLanguageResult(identifying: Boolean, allowed: Boolean?, content: String?, onDone: () -> Unit) {
    if (identifying && allowed == true && content != null) {
        LanguageIdentificationDialog(cardProse(content)) { onDone() }
    }
}

private data class HistorySummary(val versionCount: Int, val hasMore: Boolean, val lastEditedAt: Long?)

/** A labeled icon action for the bottom bar, matching [CardViewScreen]'s own action buttons
 * exactly -- min 64dp wide with 4dp vertical padding around icon+label. */
@Composable
private fun ToolsBarButton(icon: @Composable () -> Unit, label: String, onClick: () -> Unit) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier
            .clip(MaterialTheme.shapes.small)
            .clickable(onClick = onClick)
            .widthIn(min = 64.dp)
            .padding(vertical = 4.dp),
    ) {
        icon()
        Text(label, style = MaterialTheme.typography.labelSmall)
    }
}

/** A tile's shell: a tappable header (opens the full screen for this concern) plus whatever
 * summary content [body] renders beneath it. Kept deliberately plain -- no card background or
 * elevation -- so the page reads as one continuous inspector rather than a stack of cards. */
@Composable
private fun ToolTile(title: String, onClick: () -> Unit, body: @Composable () -> Unit) {
    Column(modifier = Modifier.fillMaxWidth().clickable(onClick = onClick)) {
        Text(
            title,
            style = MaterialTheme.typography.labelLarge,
            color = MaterialTheme.colorScheme.primary,
            modifier = Modifier.padding(start = 16.dp, top = 16.dp, end = 16.dp, bottom = 4.dp),
        )
        body()
    }
}

@Composable
private fun LoadingLine() {
    CircularProgressIndicator(modifier = Modifier.padding(start = 16.dp, bottom = 8.dp).size(16.dp), strokeWidth = 2.dp)
}

@Composable
private fun ErrorLine(message: String) {
    Text(
        message,
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.error,
        modifier = Modifier.padding(horizontal = 16.dp, vertical = 4.dp),
    )
}

@Composable
private fun SummaryLine(text: String) {
    Text(
        text,
        style = MaterialTheme.typography.bodyMedium,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = Modifier.padding(horizontal = 16.dp, vertical = 2.dp),
    )
}

/** [ConnectionsTileBody]'s data, computed once and shared with the tile's own visibility check
 * so "is this section empty" and "what does it show" can't drift apart. */
private data class ConnectionsSummary(
    val named: List<Triple<String, String, String>>,
    val childCount: Int,
    val outgoingCount: Int,
    val backlinkCount: Int,
) {
    val isEmpty: Boolean get() = named.isEmpty() && childCount == 0 && outgoingCount == 0 && backlinkCount == 0
}

private fun connectionsSummary(links: HolderCardLinks, neighbours: HolderCardNeighbours?): ConnectionsSummary {
    val sequence = cardSequenceLinks(neighbours)
    val named = buildList {
        links.parent?.let { add(Triple("Parent", it.cardId, it.title)) }
        sequence.follows?.let { add(Triple("Follows", it.cardId, it.title)) }
        sequence.precedes?.let { add(Triple("Precedes", it.cardId, it.title)) }
        sequence.next?.let { add(Triple("Next", it.cardId, it.title)) }
        sequence.previous?.let { add(Triple("Previous", it.cardId, it.title)) }
    }.take(3)
    return ConnectionsSummary(
        named = named,
        childCount = links.children.size,
        outgoingCount = links.outgoing.count { it.toType != "resource" },
        backlinkCount = links.backlinks.size,
    )
}

/** Named/curated relationships (parent, sequence links, up to 3 total) shown individually and
 * directly tappable to the linked card -- separate from this tile's own onClick, which opens
 * the full relationship editor. Backlinks are Holder-derived, not user-curated, so they're
 * summarized as a count rather than previewed individually. */
@Composable
private fun ConnectionsTileBody(
    summary: ConnectionsSummary,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
) {
    summary.named.forEach { (label, targetCardId, title) ->
        Text(
            "$label: $title",
            style = MaterialTheme.typography.bodyMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier
                .fillMaxWidth()
                .clickable { onNavigateToCard(targetCardId, title) }
                .padding(horizontal = 16.dp, vertical = 4.dp),
        )
    }
    val extras = buildList {
        if (summary.childCount > 0) add("${summary.childCount} ${if (summary.childCount == 1) "child" else "children"}")
        if (summary.outgoingCount > 0) add("${summary.outgoingCount} other")
        if (summary.backlinkCount > 0) {
            add("${summary.backlinkCount} ${if (summary.backlinkCount == 1) "backlink" else "backlinks"}")
        }
    }
    if (extras.isNotEmpty()) {
        SummaryLine(extras.joinToString(" · "))
    }
}

/** Filename + icon/thumbnail preview for up to 2 attached resources, matching the format the
 * full Resources screen uses -- a bare count would throw away exactly the glanceable
 * information a preview is for. */
@Composable
private fun ResourcesTileBody(projectId: String, attachments: List<HolderOutgoingLink>) {
    attachments.take(2).forEach { link ->
        val displayName = link.label ?: "Attachment"
        val kind = rememberResourceAttachmentKind(projectId, link.toCardId, displayName)
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
        ) {
            if (kind is ResourceAttachmentKind.Image) {
                ResourceImage(
                    projectId = projectId,
                    resourceId = link.toCardId,
                    altText = displayName,
                    modifier = Modifier.size(24.dp).clip(MaterialTheme.shapes.extraSmall),
                )
            } else {
                Icon(painterResource(R.drawable.ic_file), contentDescription = null, modifier = Modifier.size(24.dp))
            }
            Text(
                displayName,
                style = MaterialTheme.typography.bodyMedium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(start = 12.dp),
            )
        }
    }
    if (attachments.size > 2) {
        SummaryLine("${attachments.size - 2} more")
    }
}

/** The next upcoming milestone's own headline, not a raw list -- milestones are fully
 * user-curated, so the single most relevant one (soonest that hasn't passed, falling back to
 * the most recent past one) is more useful here than an undifferentiated list would be. */
@Composable
private fun MilestonesTileBody(milestones: List<HolderMilestone>) {
    val now = Instant.now().epochSecond
    val next = milestones.filter { it.startAt >= now }.minByOrNull { it.startAt }
        ?: milestones.maxByOrNull { it.startAt }
    next?.let { milestone ->
        val label = milestone.displayKind ?: "Milestone"
        SummaryLine("$label: ${DateUtils.formatDateTime(null, milestone.startAt * 1000, DateUtils.FORMAT_SHOW_DATE)}")
    }
    val remaining = milestones.size - 1
    if (remaining > 0) {
        SummaryLine("$remaining other ${if (remaining == 1) "milestone" else "milestones"}")
    }
}

/** "Created Sep 9 · Edited 41 minutes ago · 5 versions" -- doubles as the entry point to the
 * full History timeline (via [onClick]), so there's no separate History tile: this line already
 * carries its summary, and a second tap target for the same screen would be redundant. Tinted
 * primary, matching the other tiles' headers, so it doesn't read as inert page furniture.
 *
 * Created reads from card metadata (cheap, always correct, available before History's own
 * fetch resolves) rather than from [HistorySummary], which is deliberate: listCardHistory is
 * paginated and can come back scanLimited, so for a card with enough history the "Card created"
 * event might not even be in the loaded page. Edited/versions still come from HistorySummary,
 * appended once it's loaded rather than blocking this line's first paint on the slower fetch. */
@Composable
private fun CardVitalsLine(card: HolderCard, historySummary: HistorySummary?, onClick: () -> Unit) {
    val created = "Created ${DateUtils.formatDateTime(null, card.createdAt * 1000, DateUtils.FORMAT_SHOW_DATE)}"
    val text = historySummary?.let { summary ->
        val edited = summary.lastEditedAt?.let {
            DateUtils.getRelativeTimeSpanString(it * 1000, System.currentTimeMillis(), DateUtils.MINUTE_IN_MILLIS)
        }
        val versions = "${summary.versionCount}${if (summary.hasMore) "+" else ""} " +
            if (summary.versionCount == 1 && !summary.hasMore) "version" else "versions"
        if (edited != null) "$created · Edited $edited · $versions" else "$created · $versions"
    } ?: created
    Text(
        text,
        style = MaterialTheme.typography.bodyMedium,
        color = MaterialTheme.colorScheme.primary,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 16.dp, vertical = 12.dp),
    )
}
