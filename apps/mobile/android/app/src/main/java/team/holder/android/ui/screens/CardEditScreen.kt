package team.holder.android.ui.screens

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Check
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import team.holder.android.R
import team.holder.android.editor.CardAutosaver
import team.holder.android.editor.CardWriter
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.editor.HolderCardWriter
import team.holder.android.resource.rememberAttachMenu
import team.holder.android.ui.markdown.CompactWritingBar
import team.holder.android.ui.markdown.MarkdownFormattingToolbar
import team.holder.android.ui.markdown.UndoRedoButtons
import team.holder.android.ui.markdown.compactWritingRoom

/**
 * Edits a card, or writes a new one, saving as the user types (issue #447): nothing typed here
 * is ever thrown away. There is no Save button and no "discard changes" -- Done (or Back) just
 * leaves once the latest text is in the card. Any earlier version can be restored from the
 * card's history.
 *
 * See [CardAutosaver] for the two layers (a device-local recovery copy on every keypress, a
 * real save 900ms after typing pauses). On top of those, this screen saves immediately when the app
 * goes into the background or the screen goes away, and records itself as the open editor so
 * a cold start can reopen it.
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun CardEditScreen(
    screenTitle: String,
    initialTitle: String,
    initialContent: String,
    // Non-null only when this screen was reached by tapping a specific spot in the rendered
    // body (see HolderMarkdownViewer's onRequestEditAt / click_to_edit_position.md) -- null for
    // every other path in (the bottom-bar Edit button, long-press-anywhere, a fresh "new card"),
    // which keep today's behavior of landing at the end of the body.
    initialCursorOffset: Int? = null,
    // What an otherwise-untitled card falls back to: "Untitled" normally, or
    // "Untitled child of {parent title}" when this screen was reached via a "Create child card"
    // action -- MainActivity decides which, this screen just shows/uses whatever it's given.
    // Never blank itself.
    defaultTitle: String = "Untitled",
    projectId: String = "",
    // Only relevant on the "new card" screen (cardId == null): the parent the card is created
    // under once there's something in it.
    parentCardId: String? = null,
    cardId: String? = null,
    // The state of the card initialTitle and initialContent were read from. An existing card needs it.
    initialRevision: String = "",
    writtenByAi: Boolean = false,
    // Leaving with everything saved. The id is the card's (a new card's, once created), or null
    // for a new card that ended up with nothing in it and so was never kept.
    onDone: (cardId: String?) -> Unit,
    // Only ever called for an existing card (cardId != null) confirmed-deleted from the
    // empty-card confirmation below -- unlike onDone, this needs to pop back past the
    // now-nonexistent card's own view, not just one level.
    onDeleted: () -> Unit = {},
    // A tag for a new card, given to it once it's created; kept out of its text.
    newCardTag: String? = null,
    // Fired the moment a "new card" screen's card is first created (first autosave with text in
    // it, or an attach action).
    onCardCreated: (cardId: String) -> Unit = {},
    // Where cards are written; tests substitute a fake for libholder.
    writer: CardWriter = HolderCardWriter,
    // Null: the app's own store under filesDir.
    recoveryStore: EditorRecoveryStore? = null,
) {
    val editor = rememberCardEditor(
        initialTitle = initialTitle,
        initialContent = initialContent,
        onDone = onDone,
        initialCursorOffset = initialCursorOffset,
        defaultTitle = defaultTitle,
        projectId = projectId,
        parentCardId = parentCardId,
        cardId = cardId,
        initialRevision = initialRevision,
        writtenByAi = writtenByAi,
        onDeleted = onDeleted,
        newCardTag = newCardTag,
        onCardCreated = onCardCreated,
        writer = writer,
        recoveryStore = recoveryStore,
    )
    val activeBodyState = editor.bodyState
    val insertion = viewModel<PendingAttachmentText>()
    LaunchedEffect(insertion.text) {
        val attachmentText = insertion.text
        if (attachmentText != null) {
            activeBodyState.edit { placeCursorBeforeCharAt(length) }
            insertOwnLine(activeBodyState, attachmentText)
            insertion.text = null
        }
    }

    // The shared Attach menu: whatever is attached goes in at the cursor. Its error shows above
    // the text until the next attach.
    var attachError by remember { mutableStateOf<String?>(null) }
    val attachMenu = rememberAttachMenu(
        projectId = projectId,
        cardId = editor.cardId.orEmpty(),
        // Attaching needs a real card, even on a new card with nothing typed yet.
        beforeOpen = {
            attachError = null
            editor.ensureCardCreated() != null
        },
        onError = { attachError = it },
    ) { markdown ->
        attachError = null
        insertOwnLine(activeBodyState, markdown)
    }

    BackHandler(onBack = editor.done)

    // Short of height with the keyboard up (a phone on its side): one bar, and the text gets
    // whatever is left.
    val compact = compactWritingRoom()

    // Undo, redo, attach and Done: in the top bar, or at the end of the one bar when compact.
    val editActions: @Composable RowScope.() -> Unit = {
        UndoRedoButtons(editor.undoState)
        // Always offered, even on a still-uncreated "new card" screen: attaching
        // itself creates the card if there isn't one yet.
        if (attachMenu.attaching) {
            Box(Modifier.size(48.dp), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
            }
        } else {
            IconButton(onClick = { attachMenu.show() }) {
                Icon(painterResource(R.drawable.ic_attach_file), contentDescription = "Attach")
            }
        }
        if (editor.leaving) {
            CircularProgressIndicator(modifier = Modifier.padding(12.dp))
        } else {
            IconButton(onClick = editor.done) {
                Icon(Icons.Filled.Check, contentDescription = "Done")
            }
        }
    }

    Scaffold(
        topBar = {
            if (compact) {
                CompactWritingBar(
                    state = activeBodyState,
                    formattingShown = editor.formattingShown,
                    attaching = attachMenu.attaching,
                    leading = {
                        IconButton(onClick = editor.done) {
                            Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                        }
                    },
                    trailing = editActions,
                )
            } else TopAppBar(
                title = {
                    Column {
                        Text(screenTitle, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        editor.status?.let { SaveStatusLine(it) }
                    }
                },
                navigationIcon = {
                    IconButton(onClick = editor.done) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
                actions = editActions,
            )
        },
        bottomBar = {
            if (!compact && editor.formattingShown) {
                MarkdownFormattingToolbar(
                    state = activeBodyState,
                    modifier = Modifier.fillMaxWidth().imePadding(),
                    attaching = attachMenu.attaching,
                )
            }
        },
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
                // Compact has no bottom bar to sit on the keyboard, so the text stops at it.
                .then(if (compact) Modifier.consumeWindowInsets(innerPadding).imePadding() else Modifier)
                .padding(horizontal = 16.dp, vertical = if (compact) 4.dp else 16.dp),
        ) {
            attachError?.let { message ->
                Text(
                    text = message,
                    color = MaterialTheme.colorScheme.error,
                    modifier = Modifier.padding(bottom = 8.dp),
                )
            }
            CardEditorFields(editor, compact = compact)
        }
    }

    CardEditorDialogs(editor)
}

/** Finishes saves that outlive the editor screen's own scope (see its onDispose). */
internal object EditorSaveScope : CoroutineScope by CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)

/** Inserts [text] as its own CommonMark paragraph -- a full blank line before it (unless the
 * cursor is at the very start of the document) and after it, mirroring holder-desktop's
 * MarkdownResourceImageController.block_insertion for the same
 * `![label](holder://resource/<id>)` references, so a card edited on either platform ends up
 * with the same shape around an attached image. A single newline is only a *soft line break*
 * within the same paragraph as whatever precedes it -- inserting with just one, as this used
 * to, merges the reference into an adjacent line of text, which silently drops image
 * rendering entirely: HolderMarkdownViewer only renders `![...](holder://resource/...)` as an
 * image when it is the sole child of its own paragraph, so a merged paragraph falls back to
 * showing just the image's alt text as plain words. */
@OptIn(ExperimentalFoundationApi::class)
private fun insertOwnLine(state: TextFieldState, text: String) {
    state.edit {
        val cursor = selection.start
        val content = asCharSequence()
        val before = content.subSequence(0, cursor).toString()
        val leading = when {
            before.isEmpty() -> ""
            before.endsWith("\n\n") -> ""
            before.endsWith("\n") -> "\n"
            else -> "\n\n"
        }
        val insertion = "$leading$text\n\n"
        replace(cursor, cursor, insertion)
        placeCursorBeforeCharAt(cursor + insertion.length)
    }
}
