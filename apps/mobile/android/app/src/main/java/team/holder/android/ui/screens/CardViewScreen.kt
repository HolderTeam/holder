package team.holder.android.ui.screens

import android.content.Intent
import android.text.format.DateUtils
import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.calculateEndPadding
import androidx.compose.foundation.layout.calculateStartPadding
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCard
import team.holder.android.HolderCardLinks
import team.holder.android.HolderCardNeighbours
import team.holder.android.HolderNative
import team.holder.android.HolderSettings
import team.holder.android.OnDeviceMlKit
import team.holder.android.R
import team.holder.android.editor.CardText
import team.holder.android.editor.CardTextSaver
import team.holder.android.editor.HolderCardWriter
import team.holder.android.editor.LatestWinsSaver
import team.holder.android.editor.LiveText
import team.holder.android.editor.StoredCard
import team.holder.android.language.LanguageIdentificationDialog
import team.holder.android.language.cardProse
import team.holder.android.rememberOnDeviceMlKitLauncher
import team.holder.android.splitTitleLine
import team.holder.android.ui.CardTags
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState
import team.holder.android.ui.cardSequenceLinks
import team.holder.android.ui.markdown.HolderMarkdownViewer
import team.holder.android.ui.markdown.toggleTaskInLatest

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CardViewScreen(
    cardId: String,
    projectId: String,
    cardTitle: String,
    refreshKey: Any,
    focusMode: Boolean,
    onExitFocusMode: () -> Unit,
    // Null only for the bottom-bar Edit button (open wherever the cursor last was); a real
    // offset -- into initialContent's coordinate space, not `displayed`'s -- for every tap on
    // the rendered body itself, which is now the only in-viewer way to reach the editor (no more
    // separate long-press-anywhere gesture -- redundant once tap-to-position existed, and this
    // way a plain tap always does the same, single thing). See click_to_edit_position.md.
    // The text is what's on screen, saved, and the state of the card it's from.
    onEditRequested: (text: StoredCard, cursorOffset: Int?) -> Unit,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
    onNavigateToTag: (tag: String) -> Unit,
    onCardCreated: (cardId: String, title: String, content: String) -> Unit,
    onDeleted: () -> Unit,
    onBack: () -> Unit,
    // The rest of the card's actions, from the top bar and its menu. Defaults keep tests that
    // only look at the card itself short.
    onDetails: () -> Unit = {},
    onHistory: () -> Unit = {},
    onFocus: () -> Unit = {},
    onMoveInto: (HolderCard) -> Unit = {},
) {
    val context = LocalContext.current
    val attachments = rememberCardAttachments(projectId, cardId, refreshKey)
    val separateTitle by HolderSettings.separateTitleEnabled(context).collectAsState(initial = true)
    var state by remember(cardId, refreshKey) { mutableStateOf<LoadState<String>>(LoadState.Loading) }
    var showDeleteDialog by remember(projectId, cardId) { mutableStateOf(false) }
    var showMoveToProject by remember(projectId, cardId) { mutableStateOf(false) }
    var showOverflowMenu by remember { mutableStateOf(false) }
    var cardMeta by remember(cardId, refreshKey) { mutableStateOf<HolderCard?>(null) }
    // Where the card is: the project's name, then any cards it sits inside.
    var location by remember(cardId, refreshKey) { mutableStateOf<String?>(null) }
    // Ticks save one write at a time, newest last, so quick ticks can't overwrite each other.
    // On the app's scope: a tick still saves if the page is left straight after.
    // The card as last read or saved; what's on screen can be ahead of it by some ticks.
    var stored by remember(cardId, refreshKey) { mutableStateOf<StoredCard?>(null) }
    // Made anew with them: a tick still saving when the page reloads belongs to the text before.
    val tickSaver = remember(projectId, cardId, refreshKey) {
        val shown = object : LiveText {
            // No title, which keeps the card's own: a tick never renames it.
            override fun current() = CardText("", (state as? LoadState.Success)?.value.orEmpty())

            override suspend fun replace(expected: CardText, merged: CardText): Boolean = withContext(Dispatchers.Main.immediate) {
                (current() == expected).also { if (it) state = LoadState.Success(merged.content) }
            }
        }
        LatestWinsSaver<Unit, StoredCard>(
            scope = EditorSaveScope,
            // What's on screen now, not when it was ticked: a save before this one may have brought
            // in changes made elsewhere.
            write = {
                val from = checkNotNull(stored)
                CardTextSaver(HolderCardWriter, projectId, cardId, from.revision)
                    .save(shown.current(), baseContent = null, shown)
            },
            onResult = { _, result, newerWaiting ->
                result.onSuccess {
                    stored = it
                    cardMeta = cardMeta?.copy(title = it.text.title, updatedAt = it.updatedAt)
                }.onFailure {
                    if (!newerWaiting) {
                        stored?.let { saved -> state = LoadState.Success(saved.text.content) }
                        Toast.makeText(context, "Couldn't save the tick", Toast.LENGTH_SHORT).show()
                    }
                }
            },
        )
    }
    val scope = rememberCoroutineScope()
    // Once ticks are saved, so the editor starts from the card as it is: a line both ticked and
    // edited would otherwise clash with itself.
    // The latest one: the pager's page may no longer be in front by then.
    val latestOnEditRequested by rememberUpdatedState(onEditRequested)
    var editRequest by remember { mutableStateOf<Job?>(null) }
    val requestEdit: (Int?) -> Unit = { cursorOffset ->
        // One tap is enough, however long the save takes.
        if (editRequest?.isActive != true) {
            editRequest = scope.launch(Dispatchers.Main.immediate) {
                tickSaver.awaitIdle()
                stored?.let { latestOnEditRequested(it, cursorOffset) }
            }
        }
    }
    LaunchedEffect(cardId, projectId, refreshKey) {
        location = runCatching {
            withContext(Dispatchers.IO) {
                cardLocation(
                    HolderNative.getProject(projectId).name,
                    HolderNative.cardPath(projectId, cardId).orEmpty().map { it.second },
                )
            }
        }.getOrNull()
    }

    // Back exits focus mode instead of leaving the card, mirroring a video player's fullscreen.
    // Entering focus mode -- and the rest of the bottom action bar -- now lives in
    // CardViewPagerScreen, this screen's sole caller: a persistent bar outside the pager's
    // transformed per-page content, rather than one bar per card that visibly moved/duplicated
    // during a swipe. See CardViewPagerScreen's own doc comment for the full reasoning.
    BackHandler(enabled = focusMode) { onExitFocusMode() }

    LaunchedEffect(cardId, refreshKey) {
        state = runCatching {
            withContext(Dispatchers.IO) { HolderNative.getStoredCard(projectId, cardId) }
        }.fold(
            onSuccess = {
                stored = it
                LoadState.Success(it.text.content)
            },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    LaunchedEffect(cardId, projectId, refreshKey) {
        cardMeta = runCatching {
            withContext(Dispatchers.IO) { HolderNative.getCard(projectId, cardId) }
        }.getOrNull()
    }

    Scaffold(
        topBar = {
            if (!focusMode) {
                TopAppBar(
                    title = {
                        Column {
                            // Two lines at most: a long first line shouldn't fill the screen.
                            Text(cardTitle.ifEmpty { "Card" }, maxLines = 2, overflow = TextOverflow.Ellipsis)
                            // "Home › Recipes · Edited 3 days ago"; opens the card's history.
                            cardMeta?.let { meta ->
                                Text(
                                    listOfNotNull(location, lastEditedSummary(meta)).joinToString(" · "),
                                    style = MaterialTheme.typography.labelMedium,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.clickable(onClick = onHistory),
                                )
                            }
                        }
                    },
                    navigationIcon = {
                        IconButton(onClick = onBack) {
                            Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                        }
                    },
                    actions = {
                        val loaded = state as? LoadState.Success
                        // Edit note, not a pencil: the pencil means write a new card.
                        IconButton(onClick = { requestEdit(null) }, enabled = loaded != null) {
                            Icon(painterResource(R.drawable.ic_edit_note), contentDescription = "Edit")
                        }
                        CardAttachButton(projectId, cardId, attachments, enabled = loaded != null)
                        IconButton(onClick = onDetails) {
                            Icon(Icons.Outlined.Info, contentDescription = "Details")
                        }
                        Box {
                            IconButton(onClick = { showOverflowMenu = true }, enabled = loaded != null) {
                                Icon(Icons.Filled.MoreVert, contentDescription = "More options")
                            }
                            DropdownMenu(
                                expanded = showOverflowMenu,
                                onDismissRequest = { showOverflowMenu = false },
                            ) {
                                cardMeta?.let { meta ->
                                    DropdownMenuItem(
                                        text = { Text("Move into…") },
                                        onClick = {
                                            showOverflowMenu = false
                                            onMoveInto(meta)
                                        },
                                    )
                                }
                                DropdownMenuItem(
                                    text = { Text("Move to another project…") },
                                    onClick = {
                                        showOverflowMenu = false
                                        showMoveToProject = true
                                    },
                                )
                                DropdownMenuItem(
                                    text = { Text("History") },
                                    onClick = {
                                        showOverflowMenu = false
                                        onHistory()
                                    },
                                )
                                DropdownMenuItem(
                                    text = { Text("Focus mode") },
                                    onClick = {
                                        showOverflowMenu = false
                                        onFocus()
                                    },
                                )
                                DropdownMenuItem(
                                    text = { Text("Share") },
                                    onClick = {
                                        showOverflowMenu = false
                                        // Raw Markdown as-is, holder:// references and all -- deliberate
                                        // first-cut choice, see share_out.md.
                                        val intent = Intent(Intent.ACTION_SEND).apply {
                                            type = "text/plain"
                                            putExtra(Intent.EXTRA_TEXT, loaded!!.value)
                                        }
                                        context.startActivity(Intent.createChooser(intent, null))
                                    },
                                )
                                DropdownMenuItem(
                                    text = { Text("Delete") },
                                    onClick = {
                                        showOverflowMenu = false
                                        showDeleteDialog = true
                                    },
                                )
                            }
                        }
                    },
                )
            }
        },
    ) { innerPadding ->
        when (val current = state) {
            is LoadState.Loading -> CenteredMessage(Modifier.padding(innerPadding)) {
                CircularProgressIndicator()
            }
            is LoadState.Error -> CenteredMessage(Modifier.padding(innerPadding)) {
                Text("Failed to load card: ${current.message}")
            }
            is LoadState.Success -> {
                // Focus mode behaves as if separate-title were off, so the title stays visible
                // in the content even though the app bar (which would normally show it) is gone.
                val displayed = if (separateTitle && !focusMode) {
                    splitTitleLine(current.value, cardTitle)?.body ?: current.value
                } else {
                    current.value
                }
                // BoxWithConstraints + heightIn(min = ...) + SpaceBetween: when the card is
                // shorter than the screen, this pushes the connections summary down to the
                // bottom of the visible area instead of leaving it stranded right under a short
                // card. When the card is long enough to need scrolling, there's no leftover
                // space to distribute, so the summary just falls back to sitting directly after
                // the content, same as before.
                BoxWithConstraints(
                    modifier = Modifier
                        .padding(
                            start = innerPadding.calculateStartPadding(LocalLayoutDirection.current),
                            top = innerPadding.calculateTopPadding(),
                            end = innerPadding.calculateEndPadding(LocalLayoutDirection.current),
                        )
                        .padding(16.dp),
                ) {
                    val minHeight = maxHeight
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .heightIn(min = minHeight)
                            .verticalScroll(rememberScrollState())
                            // Only when there's truly nothing rendered to tap-to-position
                            // against (see click_to_edit_position.md) -- HolderMarkdownViewer
                            // renders no children at all for a blank `displayed`, so there's no
                            // competing per-text gesture here to double-fire against. A card
                            // with any real content keeps relying on tapping that content itself.
                            .then(
                                if (displayed.isBlank()) {
                                    Modifier.clickable { requestEdit(null) }
                                } else {
                                    Modifier
                                },
                            ),
                        verticalArrangement = Arrangement.SpaceBetween,
                    ) {
                      Column {
                        if (stored?.writtenByAi == true && stored?.text?.content == current.value) {
                            AiCredit()
                        }
                        if (!focusMode) {
                            CardTags(
                                projectId = projectId,
                                cardId = cardId,
                                refreshKey = refreshKey,
                                onTagClick = onNavigateToTag,
                                onMessage = { Toast.makeText(context, it, Toast.LENGTH_SHORT).show() },
                                modifier = Modifier.padding(bottom = 8.dp),
                                compact = true,
                            )
                        }
                        // A blank card says how to start: tapping anywhere already edits it.
                        if (displayed.isBlank()) {
                            Text(
                                "Tap to write",
                                style = MaterialTheme.typography.bodyLarge,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                        HolderMarkdownViewer(
                            markdown = displayed,
                            projectId = projectId,
                            cardId = cardId,
                            onNavigateToCard = onNavigateToCard,
                            onNavigateToTag = onNavigateToTag,
                            onCardCreated = onCardCreated,
                            // onRequestEditAt fires with an offset into `displayed`, but the
                            // editor always works in initialContent's coordinate space (see
                            // CardEditScreen's own translation back the other way) -- when
                            // `displayed` is the heading-stripped variant (separateTitle on,
                            // not in focus mode -- the one case where it's a different string
                            // than current.value at all), re-add the stripped prefix's length so
                            // both sides agree on one coordinate space regardless of how this
                            // screen happened to be showing the body at tap time.
                            onRequestEditAt = { offsetInDisplayed ->
                                val prefixLength = current.value.length - displayed.length
                                requestEdit(offsetInDisplayed + prefixLength)
                            },
                            // Ticking a box shows at once and saves in the background; a failed
                            // save puts the boxes back as last saved.
                            onToggleTask = { offsetInDisplayed ->
                                // The newest body, not the drawn one: a second tap can come before the redraw.
                                val before = (state as? LoadState.Success)?.value ?: current.value
                                val after = toggleTaskInLatest(before, displayed.length, offsetInDisplayed)
                                if (after != null) {
                                    state = LoadState.Success(after)
                                    tickSaver.submit(Unit)
                                }
                            },
                        )
                        // The card's attachments, after its text.
                        if (!focusMode) {
                            CardAttachmentStrip(
                                projectId = projectId,
                                cardId = cardId,
                                attachments = attachments,
                                modifier = Modifier.padding(top = 16.dp),
                            )
                        }
                      }
                        // Hidden in focus mode along with the rest of the chrome -- focus mode
                        // means just the card content, nothing else.
                        if (!focusMode) {
                            // One child with its room below, so SpaceBetween keeps it at the bottom.
                            Column {
                                ConnectionsSummary(
                                    cardId = cardId,
                                    projectId = projectId,
                                    refreshKey = refreshKey,
                                    onNavigateToCard = onNavigateToCard,
                                )
                                // Room to scroll the last line clear of the pencil (56dp, 16dp margin).
                                Spacer(Modifier.height(72.dp))
                            }
                        }
                    }
                }
            }
        }
    }

    if (showMoveToProject) {
        MoveToProjectDialog(
            projectId = projectId,
            cardId = cardId,
            cardTitle = cardTitle.ifEmpty { "this card" },
            onDismiss = { showMoveToProject = false },
            onMoved = {
                showMoveToProject = false
                onDeleted()
            },
        )
    }

    if (showDeleteDialog) {
        TrashCardDialog(
            projectId = projectId,
            cardId = cardId,
            cardTitle = cardTitle.ifEmpty { "this card" },
            onDismiss = { showDeleteDialog = false },
            onTrashed = {
                showDeleteDialog = false
                onDeleted()
            },
        )
    }
}

/** A labeled icon action for the card viewer's bottom action bar -- min 72dp wide with 8dp
 * vertical padding around icon+label, so the combined touch target stays comfortably above
 * Android's 48dp minimum even though the visible icon itself is smaller. Not private: the bar
 * itself now lives in CardViewPagerScreen (this screen's sole caller), which reuses this same
 * button rather than duplicating it. */
@Composable
fun CardViewActionButton(icon: @Composable () -> Unit, label: String, onClick: () -> Unit) {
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

/** "Edited 9 days ago", as the card lists say it, or "Created 9 days ago" for a card that's
 * never been touched since: otherwise a never-edited card would claim an edit that didn't happen. */
private fun lastEditedSummary(card: HolderCard): String {
    val neverEdited = card.updatedAt == card.createdAt
    val label = editedLabel(if (neverEdited) card.createdAt else card.updatedAt)
    return (if (neverEdited) "Created " else "Edited ") + sentenceTail(label)
}

/** "Yesterday" reads "yesterday" after a word; a date such as "12 Dec" keeps its capital. */
internal fun sentenceTail(label: String): String =
    if (label in setOf("Just now", "Yesterday", "Today", "Tomorrow")) label.lowercase() else label

/** "Home › Recipes": the project's name, then the cards [path] runs through, leaving out the
 * card itself (the last of [path]). */
internal fun cardLocation(projectName: String, path: List<String>): String =
    (listOf(projectName) + path.dropLast(1)).joinToString(" › ")

/**
 * A concise, read-only glance at cardId's connections, appended below the card content -- the
 * full editable graph lives in ConnectionsScreen, reached via the top bar's Connections icon.
 */
@Composable
private fun ConnectionsSummary(
    cardId: String,
    projectId: String,
    refreshKey: Any,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
) {
    var state by remember(cardId, refreshKey) { mutableStateOf<LoadState<HolderCardLinks>>(LoadState.Loading) }

    LaunchedEffect(cardId, refreshKey) {
        state = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    val links = (state as? LoadState.Success)?.value

    if (links == null) return
    val navigableOutgoing = links.outgoingCards
    val isEmpty = links.parent == null && links.children.isEmpty() &&
        navigableOutgoing.isEmpty() && links.backlinks.isEmpty()
    if (isEmpty) return

    Column(modifier = Modifier.padding(top = 24.dp)) {
        HorizontalDivider()
        links.parent?.let { parent ->
            ConnectionSummaryLinkRow(label = "Child of", title = parent.title) {
                onNavigateToCard(parent.cardId, parent.title)
            }
        }
        links.children.forEach { child ->
            ConnectionSummaryLinkRow(label = "Parent of", title = child.title) {
                onNavigateToCard(child.cardId, child.title)
            }
        }
        navigableOutgoing.forEach { link ->
            ConnectionSummaryLinkRow(
                label = HolderNative.linkKindLabel(link.kind, forward = true),
                title = link.toTitle ?: link.toCardId,
                linkLabel = link.label,
            ) { onNavigateToCard(link.toCardId, link.toTitle ?: "") }
        }
        links.backlinks.forEach { link ->
            ConnectionSummaryLinkRow(
                label = HolderNative.linkKindLabel(link.kind, forward = false),
                title = link.fromTitle ?: link.fromCardId,
                linkLabel = link.label,
            ) { onNavigateToCard(link.fromCardId, link.fromTitle ?: "") }
        }
    }
}

/** A connections-summary row, self-describing its relationship (e.g. "Depends on: Finish
 * The holder-core Split", "Parent of: Sub Card") rather than grouping same-relationship rows
 * under a shared section header. linkLabel is the link's own free-text annotation (distinct
 * from label, the kind's display word) -- muted and middle-dot-separated so it reads as a note
 * about the connection rather than a continuation of the title, matching ConnectionsScreen.
 * Ellipsized rather than wrapped: this summary is meant to stay glanceable even when kind +
 * title + linkLabel together would otherwise run past one line. */
@Composable
private fun ConnectionSummaryLinkRow(label: String, title: String, linkLabel: String? = null, onClick: () -> Unit) {
    Text(
        buildAnnotatedString {
            withStyle(SpanStyle(color = MaterialTheme.colorScheme.primary)) { append(label) }
            append(": ")
            append(title)
            if (!linkLabel.isNullOrBlank()) {
                withStyle(SpanStyle(color = MaterialTheme.colorScheme.onSurfaceVariant)) {
                    append(" · ")
                    append(linkLabel)
                }
            }
        },
        style = MaterialTheme.typography.bodyMedium,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(vertical = 6.dp),
    )
}
