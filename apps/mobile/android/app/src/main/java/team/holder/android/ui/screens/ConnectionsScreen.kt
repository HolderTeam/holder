package team.holder.android.ui.screens

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.List
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCardLinks
import team.holder.android.HolderCardNeighbours
import team.holder.android.HolderNative
import team.holder.android.HolderOutgoingLink
import team.holder.android.R
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.ConnectionsGraphView
import team.holder.android.ui.LoadState
import team.holder.android.ui.MentionExcerpt
import team.holder.android.ui.duplicateCards
import team.holder.android.ui.mentionExcerpt
import team.holder.android.ui.mentionOpening
import team.holder.android.ui.mentionPlace
import team.holder.android.language.PrimaryLanguage
import team.holder.android.ui.buildConnectionGraphNodes
import team.holder.android.ui.cardSequenceLinks

/**
 * The full relationship editor, reached from the Tools dashboard's Connections tile: hierarchy
 * (parent/children, shown automatically like desktop Holder's Connections tool) and explicit
 * front-matter links, with add/remove for outgoing links. Parent/children and backlinks are
 * read-only here -- hierarchy moves through parent_card_id (not this screen), and a backlink's
 * own from-card owns that connection. "Mentioned here" follows: cards whose titles this card
 * mentions but doesn't link to yet, each with a Link button.
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun ConnectionsScreen(
    cardId: String,
    projectId: String,
    cardTitle: String,
    refreshKey: Any,
    onAddConnection: () -> Unit,
    // The pencil: write a new card connected to this one.
    onWriteCard: () -> Unit = {},
    onNavigateToCard: (cardId: String, title: String) -> Unit,
    onBack: () -> Unit,
) {
    var linksState by remember(cardId) { mutableStateOf<LoadState<HolderCardLinks>>(LoadState.Loading) }
    // The four cards around this one, for the Next/Previous/Follows/Precedes rows (issue #720).
    // Failing just leaves those rows off.
    var neighbours by remember(cardId) { mutableStateOf<HolderCardNeighbours?>(null) }
    var menuOpenFor by remember { mutableStateOf<String?>(null) }
    var pendingRemove by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    // Guards remove against double-tap, same rationale as other screens' isSubmitting.
    var isSubmitting by remember { mutableStateOf(false) }
    val scope = rememberCoroutineScope()

    var showMap by remember { mutableStateOf(false) }
    // Recentering the Map stays entirely internal -- it never touches cardId/cardTitle (that
    // would change what List mode shows) or navigates away (onNavigateToCard), it just refetches
    // links for whichever card was last tapped, same as drilling into a new card but without a
    // screen transition.
    var mapCenterCardId by remember(cardId) { mutableStateOf(cardId) }
    var mapCenterCardTitle by remember(cardId) { mutableStateOf(cardTitle) }
    // The centre's links and neighbours, loaded together and for one card, so the Map never
    // shows a new centre with the last one's connections.
    var mapLoad by remember(cardId) { mutableStateOf<MapLoad?>(null) }
    // Cards this one mentions, from the derived lane: they arrive after the rest and go last, so
    // nothing above them moves. Linking one takes its row away; the rest stay where they are.
    var mentions by remember(cardId) { mutableStateOf<List<Mention>>(emptyList()) }
    var linking by remember(cardId) { mutableStateOf<String?>(null) }
    val context = LocalContext.current

    suspend fun refresh() {
        linksState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    LaunchedEffect(cardId, refreshKey) { refresh() }

    // Gated on showMap -- no reason to double every List-mode open's listCardLinks call with an
    // identical Map fetch nobody asked for; re-fires (cheaply, cache-warm) each time Map opens.
    LaunchedEffect(mapCenterCardId, refreshKey, showMap) {
        if (!showMap) return@LaunchedEffect
        val center = mapCenterCardId
        val links = runCatching { withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, center) } }
        links.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        val around = if (links.isSuccess) loadNeighbours(projectId, center) else null
        mapLoad = MapLoad(center, links.fold(
            onSuccess = { LoadState.Success(it to around) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        ))
    }

    LaunchedEffect(cardId, projectId, refreshKey) { neighbours = loadNeighbours(projectId, cardId) }

    LaunchedEffect(cardId, projectId, refreshKey) {
        mentions = loadMentions(projectId, cardId, cardTitle, PrimaryLanguage.get(context))
    }

    fun link(mention: Mention) {
        if (linking != null) return
        linking = mention.cardId
        scope.launch {
            val linked = runCatching {
                withContext(Dispatchers.IO) {
                    HolderNative.addCardLink(projectId, cardId, mention.cardId, "ref", ifAbsent = true)
                }
            }
            linking = null
            if (linked.isSuccess) mentions = mentions.filter { it.cardId != mention.cardId }
            refresh()
        }
    }

    fun remove(link: HolderOutgoingLink) {
        if (isSubmitting) return
        isSubmitting = true
        pendingRemove = null
        scope.launch {
            runCatching {
                withContext(Dispatchers.IO) { HolderNative.removeCardLink(projectId, cardId, link.toCardId, link.kind) }
            }
            isSubmitting = false
            refresh()
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(cardTitle.ifEmpty { "Card" })
                        Text(
                            "Connections",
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
                actions = {
                    // + adds a connection to a card that exists; the corner is the pencil.
                    IconButton(onClick = onAddConnection) {
                        Icon(Icons.Filled.Add, contentDescription = "Add connection")
                    }
                    IconButton(onClick = { showMap = !showMap }) {
                        if (showMap) {
                            Icon(Icons.AutoMirrored.Filled.List, contentDescription = "Switch to List view")
                        } else {
                            Icon(painterResource(R.drawable.ic_account_tree), contentDescription = "Switch to Map view")
                        }
                    }
                },
            )
        },
        floatingActionButton = {
            FloatingActionButton(onClick = onWriteCard) {
                Icon(Icons.Filled.Edit, contentDescription = "Write a connected card")
            }
        },
    ) { innerPadding ->
        Box(modifier = Modifier.fillMaxSize()) {
            if (showMap) {
                when (val state = mapLoad?.takeIf { it.centerCardId == mapCenterCardId }?.state ?: LoadState.Loading) {
                    is LoadState.Loading ->
                        CenteredMessage(Modifier.fillMaxSize().padding(innerPadding)) { CircularProgressIndicator() }
                    is LoadState.Error ->
                        CenteredMessage(Modifier.fillMaxSize().padding(innerPadding)) {
                            Text("Failed to load connections: ${state.message}")
                        }
                    is LoadState.Success -> {
                        val (links, mapNeighbours) = state.value
                        val sequence = cardSequenceLinks(mapNeighbours)
                        ConnectionsGraphView(
                            centerTitle = mapCenterCardTitle,
                            nodes = buildConnectionGraphNodes(links, sequence),
                            onNodeClick = { node ->
                                mapCenterCardId = node.cardId
                                mapCenterCardTitle = node.title
                            },
                            onNodeOpen = { node -> onNavigateToCard(node.cardId, node.title) },
                            onCenterOpen = { onNavigateToCard(mapCenterCardId, mapCenterCardTitle) },
                            modifier = Modifier.fillMaxSize().padding(innerPadding),
                        )
                    }
                }
            } else {
                when (val state = linksState) {
                    is LoadState.Loading -> CenteredMessage(Modifier.fillMaxSize()) { CircularProgressIndicator() }
                    is LoadState.Error ->
                        CenteredMessage(Modifier.fillMaxSize()) { Text("Failed to load connections: ${state.message}") }
                    is LoadState.Success -> {
                        val links = state.value
                        val sequence = cardSequenceLinks(neighbours)
                        // Excludes "resource" links (a photo attached via the toolbar's structural
                        // attachment record) -- those live on the Tools dashboard's Resources tile
                        // instead, since there's no card to navigate to or manage here.
                        val navigableOutgoing = links.outgoing.filter { it.toType != "resource" }
                        val noConnections = links.parent == null && links.children.isEmpty() &&
                            navigableOutgoing.isEmpty() && links.backlinks.isEmpty() &&
                            sequence.next == null && sequence.previous == null &&
                            sequence.follows == null && sequence.precedes == null
                        // Room at the end so the last row's Link clears the pencil.
                        LazyColumn(
                            modifier = Modifier.padding(innerPadding),
                            contentPadding = PaddingValues(bottom = 88.dp),
                        ) {
                            if (noConnections) {
                                item {
                                    Text(
                                        "No connections yet",
                                        style = MaterialTheme.typography.bodyMedium,
                                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                                        modifier = Modifier.padding(16.dp),
                                    )
                                }
                            } else {
                                item { SectionHeader("Connections") }
                                sequence.next?.let { next ->
                                    item {
                                        ConnectionRow(label = "Next", title = next.title) {
                                            onNavigateToCard(next.cardId, next.title)
                                        }
                                    }
                                }
                                sequence.previous?.let { previous ->
                                    item {
                                        ConnectionRow(label = "Previous", title = previous.title) {
                                            onNavigateToCard(previous.cardId, previous.title)
                                        }
                                    }
                                }
                                sequence.follows?.let { follows ->
                                    item {
                                        ConnectionRow(label = "Follows", title = follows.title) {
                                            onNavigateToCard(follows.cardId, follows.title)
                                        }
                                    }
                                }
                                sequence.precedes?.let { precedes ->
                                    item {
                                        ConnectionRow(label = "Precedes", title = precedes.title) {
                                            onNavigateToCard(precedes.cardId, precedes.title)
                                        }
                                    }
                                }
                                links.parent?.let { parent ->
                                    item {
                                        ConnectionRow(label = "Child of", title = parent.title) {
                                            onNavigateToCard(parent.cardId, parent.title)
                                        }
                                    }
                                }
                                items(links.children, key = { "child:${it.cardId}" }) { child ->
                                    ConnectionRow(label = "Parent of", title = child.title) {
                                        onNavigateToCard(child.cardId, child.title)
                                    }
                                }
                                items(navigableOutgoing, key = { "out:${it.toCardId}:${it.kind}" }) { link ->
                                    Box {
                                        ListItem(
                                            content = {
                                                Text(
                                                    connectionHeadline(
                                                        kindLabel = HolderNative.linkKindLabel(link.kind, forward = true),
                                                        title = link.toTitle ?: link.toCardId,
                                                        label = link.label,
                                                        primary = MaterialTheme.colorScheme.primary,
                                                        muted = MaterialTheme.colorScheme.onSurfaceVariant,
                                                    ),
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis,
                                                )
                                            },
                                            modifier = Modifier.combinedClickable(
                                                onClick = { onNavigateToCard(link.toCardId, link.toTitle ?: "") },
                                                onLongClick = { menuOpenFor = "${link.toCardId}:${link.kind}" },
                                            ),
                                        )
                                        DropdownMenu(
                                            expanded = menuOpenFor == "${link.toCardId}:${link.kind}",
                                            onDismissRequest = { menuOpenFor = null },
                                        ) {
                                            DropdownMenuItem(
                                                text = { Text("Remove") },
                                                onClick = {
                                                    menuOpenFor = null
                                                    pendingRemove = link
                                                },
                                            )
                                        }
                                    }
                                }
                                items(links.backlinks, key = { "back:${it.fromCardId}:${it.kind}" }) { link ->
                                    ListItem(
                                        content = {
                                            Text(
                                                connectionHeadline(
                                                    kindLabel = HolderNative.linkKindLabel(link.kind, forward = false),
                                                    title = link.fromTitle ?: link.fromCardId,
                                                    label = link.label,
                                                    primary = MaterialTheme.colorScheme.primary,
                                                    muted = MaterialTheme.colorScheme.onSurfaceVariant,
                                                ),
                                                maxLines = 1,
                                                overflow = TextOverflow.Ellipsis,
                                            )
                                        },
                                        modifier = Modifier.combinedClickable(
                                            onClick = { onNavigateToCard(link.fromCardId, link.fromTitle ?: "") },
                                            onLongClick = {},
                                        ),
                                    )
                                }
                            }
                            if (mentions.isNotEmpty()) {
                                item { SectionHeader("Mentioned here") }
                                items(mentions, key = { "mention:${it.cardId}" }) { mention ->
                                    MentionRow(
                                        mention = mention,
                                        linking = linking == mention.cardId,
                                        onOpen = { onNavigateToCard(mention.cardId, mention.title) },
                                        onLink = { link(mention) },
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    pendingRemove?.let { link ->
        AlertDialog(
            onDismissRequest = { pendingRemove = null },
            title = { Text("Remove connection to \"${link.toTitle ?: link.toCardId}\"?") },
            confirmButton = {
                TextButton(onClick = { remove(link) }) { Text("Remove") }
            },
            dismissButton = {
                TextButton(onClick = { pendingRemove = null }) { Text("Cancel") }
            },
        )
    }
}

/** A single-line "Label: Title" row (e.g. "Next: Finish The Split") for connections that carry
 * no extra annotation -- Next/Previous/Follows/Precedes and the hierarchy links. Outgoing and
 * backlinks use connectionHeadline directly instead, since they can carry a custom label. */
@Composable
private fun ConnectionRow(label: String, title: String, onClick: () -> Unit) {
    ListItem(
        content = {
            Text(
                connectionHeadline(
                    kindLabel = label,
                    title = title,
                    label = null,
                    primary = MaterialTheme.colorScheme.primary,
                    muted = MaterialTheme.colorScheme.onSurfaceVariant,
                ),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        },
        modifier = Modifier.combinedClickable(onClick = onClick, onLongClick = {}),
    )
}

@Composable
private fun SectionHeader(title: String) {
    Column(modifier = Modifier.padding(start = 16.dp, top = 12.dp, end = 16.dp, bottom = 4.dp)) {
        Text(title, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
    }
}

/** "Depends on: My New Card" or, with a custom label, "Depends on: My New Card · waiting on
 * review" -- kept to one line (see the Text callers' maxLines) rather than splitting the
 * relationship onto its own line below the title, which reads as if it were describing the
 * linked card itself rather than the relationship to it. The custom label gets a muted color
 * (distinct from both the default title black and the primary-colored kind) so it reads as an
 * annotation rather than a continuation of the title -- a plain separator alone (dash, colon)
 * doesn't achieve that since both sides would still be the same color. */
private fun connectionHeadline(kindLabel: String, title: String, label: String?, primary: Color, muted: Color) =
    buildAnnotatedString {
        withStyle(SpanStyle(color = primary)) { append(kindLabel) }
        append(": ")
        append(title)
        if (!label.isNullOrBlank()) {
            withStyle(SpanStyle(color = muted)) {
                append(" · ")
                append(label)
            }
        }
    }

/** A card this one mentions by title: where it is mentioned, and, when other cards share its
 * title, where it sits and how it starts, so the right one is linked. */
internal data class Mention(
    val cardId: String,
    val title: String,
    val excerpt: MentionExcerpt?,
    val place: String?,
)

/** The cards [cardId] mentions and doesn't link to, best first, or none when they can't be
 * found. The card's text is read once, for every excerpt. */
internal suspend fun loadMentions(
    projectId: String,
    cardId: String,
    cardTitle: String,
    language: String,
    readCard: (projectId: String, cardId: String) -> SameTitled = ::readSameTitled,
): List<Mention> {
    val result = runCatching {
        withContext(Dispatchers.IO) {
            val links = HolderNative.cardConnections(projectId, cardId, language).links
            if (links.isEmpty()) return@withContext emptyList()
            val content = HolderNative.getCardContent(projectId, cardId)
            // A card that shares its title is read to tell it apart. One that can't be read, as
            // when it went to the trash since it was matched, is left out on its own.
            val found = links.mapNotNull { link ->
                if (!link.ambiguous) return@mapNotNull link to null
                val read = runCatching { readCard(projectId, link.card.cardId) }
                read.exceptionOrNull()?.let { if (it is CancellationException) throw it }
                read.getOrNull()?.let { link to it }
            }
            val duplicates = duplicateCards(
                found.mapNotNull { (link, card) -> card?.let { link.card.cardId to listOf(it.title, it.parentCardId, it.content) } }.toMap(),
            )
            found.map { (link, card) ->
                val excerpt = link.body.firstOrNull()?.let { mentionExcerpt(content, it.start, it.end) }
                    ?: link.title.firstOrNull()?.let { mentionExcerpt(cardTitle, it.start, it.end) }
                val place = card?.let {
                    val opening = mentionOpening(it.content, it.title)
                        ?: "Edited ${editedLabel(it.updatedAt).replaceFirstChar { c -> c.lowercase() }}"
                    val duplicate = if (link.card.cardId in duplicates) " (duplicate)" else ""
                    listOfNotNull(mentionPlace(it.path), opening).joinToString(" · ") + duplicate
                }
                Mention(link.card.cardId, link.card.title, excerpt, place)
            }
        }
    }
    result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
    return result.getOrDefault(emptyList())
}

/** What tells a card apart from others with its title. */
internal class SameTitled(
    val title: String,
    val parentCardId: String?,
    val content: String,
    val updatedAt: Long,
    val path: List<Pair<String, String>>?,
)

internal fun readSameTitled(projectId: String, cardId: String): SameTitled {
    val card = HolderNative.getCard(projectId, cardId)
    return SameTitled(
        card.title,
        card.parentCardId,
        HolderNative.getCardContent(projectId, cardId),
        card.updatedAt,
        HolderNative.cardPath(projectId, cardId),
    )
}

/** One "Mentioned here" card: its title, where this card mentions it, and Link. */
@Composable
private fun MentionRow(mention: Mention, linking: Boolean, onOpen: () -> Unit, onLink: () -> Unit) {
    val muted = MaterialTheme.colorScheme.onSurfaceVariant
    ListItem(
        content = { Text(mention.title.ifBlank { "Untitled" }, maxLines = 1, overflow = TextOverflow.Ellipsis) },
        supportingContent = {
            Column {
                mention.place?.let { Text(it, style = MaterialTheme.typography.labelSmall, color = muted, maxLines = 2, overflow = TextOverflow.Ellipsis) }
                mention.excerpt?.let { excerpt ->
                    Text(
                        buildAnnotatedString {
                            append(excerpt.before)
                            withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append(excerpt.match) }
                            append(excerpt.after)
                        },
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        },
        trailingContent = {
            TextButton(onClick = onLink, enabled = !linking) { Text("Link") }
        },
        modifier = Modifier.combinedClickable(onClick = onOpen, onLongClick = {}),
    )
}

/** [cardId]'s neighbours, or null when they couldn't be read. */
private suspend fun loadNeighbours(projectId: String, cardId: String): HolderCardNeighbours? {
    val result = runCatching { withContext(Dispatchers.IO) { HolderNative.cardNeighbours(projectId, cardId) } }
    result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
    return result.getOrNull()
}

/** What the Map has loaded for [centerCardId]: its links and neighbours, as one result. */
private data class MapLoad(
    val centerCardId: String,
    val state: LoadState<Pair<HolderCardLinks, HolderCardNeighbours?>>,
)
