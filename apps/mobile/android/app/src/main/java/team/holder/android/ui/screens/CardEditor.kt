package team.holder.android.ui.screens

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.UndoState
import androidx.compose.foundation.text.input.rememberTextFieldState
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderSettings
import team.holder.android.combineTitleAndBody
import team.holder.android.editor.CardAutosaver
import team.holder.android.editor.CardText
import team.holder.android.editor.EditorFields
import team.holder.android.editor.mergeIn
import team.holder.android.editor.CardWriter
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.editor.EditorSnapshot
import team.holder.android.editor.HolderCardWriter
import team.holder.android.splitTitleLine
import team.holder.android.titleFromFirstLine
import team.holder.android.ui.markdown.HolderMarkdownEditor
import team.holder.android.ui.markdown.sentenceCapitals
import team.holder.android.ui.markdown.trimTrailingWhitespaceForSave

/**
 * The card editor itself, without a screen around it: the text fields, the title rule, saving
 * as the user types (issue #447), Done, and what happens to a card left empty. The card editor
 * screen and the start page's writing box are both this, so they behave the same.
 *
 * See [CardAutosaver] for the two layers (a device-local recovery copy on every keypress, a
 * real save 900ms after typing pauses). On top of those, the editor saves immediately when the
 * app goes into the background or the editor goes away.
 */
class CardEditor internal constructor(
    val separateTitle: Boolean,
    val titleState: TextFieldState,
    // The body field in use: the one under the title, or the only one in First line mode.
    val bodyState: TextFieldState,
    val defaultTitle: String,
    val showAiCredit: Boolean,
    val capitalizeSentences: Boolean,
    private val titleFocusedState: MutableState<Boolean>,
    // Null until there's something to report (a new card with nothing typed shows no status).
    val status: CardAutosaver.Status?,
    // The card's id: the one it opened with, or a new card's once the autosaver has created it.
    val cardId: String?,
    val leaving: Boolean,
    val isBlank: () -> Boolean,
    // Attaching needs a real card, even on a new card with nothing typed yet.
    val ensureCardCreated: suspend () -> String?,
    // Done and Back: make sure the latest text is in the card, then leave.
    val done: () -> Unit,
    internal val dialogs: @Composable () -> Unit,
) {
    val titleFocused: Boolean get() = titleFocusedState.value
    fun setTitleFocused(focused: Boolean) {
        titleFocusedState.value = focused
    }

    // Undo/redo acts on whichever field last had focus (defaulting to the body, since that's
    // where most editing happens); each TextFieldState tracks its own history independently
    // via its built-in undoState.
    val undoState: UndoState get() = if (separateTitle && titleFocused) titleState.undoState else bodyState.undoState

    // Formatting only makes sense for the body -- not while the plain single-line Title field
    // has focus in Separate mode; always in First line mode, since there's only the one field.
    val formattingShown: Boolean get() = !separateTitle || !titleFocused
}

/** The editor's fields for [CardAutosaver], which is made before the functions that read them. */
private class DeferredEditorFields : EditorFields {
    lateinit var snapshot: () -> EditorSnapshot
    lateinit var show: (CardText) -> Unit

    override fun snapshot() = snapshot.invoke()

    // On the main thread and in one go, so nothing can be typed between looking and changing.
    override suspend fun replace(expected: CardText, merged: CardText): Boolean = withContext(Dispatchers.Main.immediate) {
        (snapshot().text == expected).also { if (it) show(merged) }
    }
}

/**
 * Remembers a [CardEditor] for one card: an existing one ([cardId]) or a new one, created in
 * [projectId] (under [parentCardId]) by its first save with any text in it.
 *
 * [keepsSession]: the card editor screen survives the activity being recreated or the process
 * dying with its text and card (saveable state), and records itself as the open editor so a
 * cold start can reopen it. The start page's box doesn't: it loads its card afresh each time,
 * so text edited elsewhere in the meantime is never written over.
 *
 * [blankStart]: a new card in First line mode starts empty, rather than with a `# Untitled`
 * line to type over.
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun rememberCardEditor(
    initialTitle: String,
    initialContent: String,
    onDone: (cardId: String?) -> Unit,
    initialCursorOffset: Int? = null,
    defaultTitle: String = "Untitled",
    projectId: String = "",
    parentCardId: String? = null,
    cardId: String? = null,
    // The state of the card initialTitle and initialContent were read from. An existing card needs it.
    initialRevision: String = "",
    onDeleted: () -> Unit = {},
    // Given to a new card once it's created; kept out of its text.
    newCardTag: String? = null,
    onCardCreated: (cardId: String) -> Unit = {},
    writer: CardWriter = HolderCardWriter,
    recoveryStore: EditorRecoveryStore? = null,
    keepsSession: Boolean = true,
    blankStart: Boolean = false,
    writtenByAi: Boolean = false,
): CardEditor {
    val context = LocalContext.current
    // Every launch on this scope says Dispatchers.Main.immediate explicitly: under the Compose
    // test harness the scope doesn't bring work back to the main thread after a withContext(IO)
    // save, and what follows (navigation, focus) has to run there.
    val scope = rememberCoroutineScope()
    // Null until DataStore has answered: the editor's text depends on these (title mode, how
    // whitespace is trimmed), so autosave waits for them rather than "saving" a reformatting.
    val separateTitleSetting by HolderSettings.separateTitleEnabled(context).collectAsState(initial = null)
    val preserveTrailingWhitespaceSetting by HolderSettings.preserveTrailingWhitespace(context).collectAsState(initial = null)
    val trimTwoSpaceLineEndingsSetting by HolderSettings.trimTwoSpaceLineEndings(context).collectAsState(initial = null)
    val manualCapitalization by HolderSettings.manualCapitalization(context).collectAsState(initial = false)
    val trimWhitespaceInCodeBlocksSetting by HolderSettings.trimWhitespaceInCodeBlocks(context).collectAsState(initial = null)
    val settingsLoaded = separateTitleSetting != null && preserveTrailingWhitespaceSetting != null &&
        trimTwoSpaceLineEndingsSetting != null && trimWhitespaceInCodeBlocksSetting != null
    val separateTitle = separateTitleSetting ?: true

    // Two independent field states, one per mode -- only one is ever shown, but both are
    // deterministically derived from initialContent regardless of which value `separateTitle`
    // resolves to (it loads asynchronously from DataStore), so whichever ends up displayed is
    // already correctly initialized. See splitTitleLine/combineTitleAndBody: a card's first line
    // is its title, as a `# Title` heading or as plain text, and saving keeps whichever it was,
    // so switching modes is non-destructive.
    @Composable
    fun fieldState(text: String, selection: TextRange = TextRange(text.length)): TextFieldState =
        // Saveable: all three survive process death via their own built-in Saver.
        if (keepsSession) rememberTextFieldState(text, selection) else remember { TextFieldState(text, selection) }

    val titleState = fieldState(initialTitle)
    val initialSplit = remember(initialContent, initialTitle) { splitTitleLine(initialContent, initialTitle) }
    val initialSeparateBody = initialSplit?.body ?: initialContent
    // Saved back the way it came: a plain first-line title stays plain. New cards get a heading.
    var titleAsHeading by remember { mutableStateOf(initialSplit?.asHeading ?: true) }
    val initialFirstLineBody = remember(initialContent) {
        if (blankStart) initialContent else initialContent.ifBlank { "# $defaultTitle\n\n" }
    }

    // initialCursorOffset arrives measured against initialContent itself (see
    // HolderMarkdownViewer's onRequestEditAt / CardViewScreen's translation of a tap into that
    // coordinate space) -- separateBodyState needs it re-based onto initialSeparateBody, which is
    // initialContent with its leading "# Title" heading (and the blank line after it) already
    // stripped off the front. firstLineBodyState shows initialContent verbatim (short of the
    // blank-card fallback above, which a tap could never have produced an offset against in the
    // first place), so it takes the same offset unchanged. Both coerce into range as cheap
    // insurance against a stale offset from a body that's changed length since the tap, not a
    // case expected to actually happen in the normal flow.
    val headingPrefixLength = initialContent.length - initialSeparateBody.length
    val separateBodyState = fieldState(
        initialSeparateBody,
        TextRange(
            (initialCursorOffset?.minus(headingPrefixLength) ?: initialSeparateBody.length)
                .coerceIn(0, initialSeparateBody.length),
        ),
    )
    val firstLineBodyState = fieldState(
        initialFirstLineBody,
        TextRange((initialCursorOffset ?: initialFirstLineBody.length).coerceIn(0, initialFirstLineBody.length)),
    )
    val titleFocused = remember { mutableStateOf(false) }
    val bodyState = if (separateTitle) separateBodyState else firstLineBodyState

    // Starts as the passed-in cardId (null for a new card) and gains a real value the moment
    // the autosaver creates the card. Saveable (with keepsSession), with the recovery key, so
    // an activity recreated by Android carries on with the same card and recovery copy instead
    // of creating a second one.
    var currentCardId by if (keepsSession) rememberSaveable { mutableStateOf(cardId) } else remember { mutableStateOf(cardId) }
    var recoveryKey by if (keepsSession) rememberSaveable { mutableStateOf<String?>(null) } else remember { mutableStateOf<String?>(null) }
    var status by remember { mutableStateOf<CardAutosaver.Status?>(if (cardId != null) CardAutosaver.Status.Saved else null) }
    // With the fields' text, so an editor recreated by Android still saves from where it started.
    var revision by if (keepsSession) rememberSaveable { mutableStateOf(initialRevision) } else remember { mutableStateOf(initialRevision) }
    val store = recoveryStore ?: remember { EditorRecoveryStore.forContext(context) }
    // Set below, once the functions reading and changing the fields exist.
    val fields = remember { DeferredEditorFields() }
    val autosaver = remember {
        CardAutosaver(
            scope = scope,
            writer = writer,
            store = store,
            projectId = projectId,
            parentCardId = parentCardId,
            initialCardId = currentCardId,
            initialRecoveryKey = recoveryKey,
            initialSaved = null,
            newCardTag = newCardTag,
            initialRevision = revision,
            fields = fields,
            onRevision = { revision = it },
            onCardCreated = { id ->
                currentCardId = id
                recoveryKey = EditorRecoveryStore.keyFor(projectId, id)
                onCardCreated(id)
            },
            onStatus = { status = it },
        )
    }
    LaunchedEffect(Unit) { if (recoveryKey == null) recoveryKey = autosaver.recoveryKey }

    // The open editor, for reopening after a cold start; cleared when it's left normally.
    if (keepsSession) {
        LaunchedEffect(currentCardId, recoveryKey) {
            val key = recoveryKey ?: return@LaunchedEffect
            runCatching { HolderSettings.setEditorSession(context, HolderSettings.EditorSession(projectId, currentCardId, key)) }
        }
    }

    // What would be saved for the given field texts. Shared by the live editor and by the text
    // the editor opened with, so the two compare equal unless the user actually changed
    // something (the same trimming and title rules apply to both).
    fun snapshotOf(title: String, separateBody: String, firstLineBody: String, cursor: Int): EditorSnapshot {
        // Falls all the way back to defaultTitle (never blank): a card with real content
        // shouldn't be unsaveable just because its Title field (Separate mode) was left empty.
        val derivedTitle = if (separateTitle) {
            title.ifBlank { titleFromFirstLine(separateBody).ifBlank { defaultTitle } }
        } else {
            titleFromFirstLine(firstLineBody).ifBlank { defaultTitle }
        }
        val raw = if (separateTitle) {
            // No title typed: the body's own first line is the title, so the body is saved
            // as it is rather than with that line repeated above it as a heading.
            if (title.isBlank() && separateBody.isNotBlank()) separateBody
            else combineTitleAndBody(derivedTitle, separateBody, titleAsHeading)
        } else {
            firstLineBody.ifBlank { "# $derivedTitle\n\n" }
        }
        val content = trimTrailingWhitespaceForSave(
            raw,
            preserve = preserveTrailingWhitespaceSetting ?: false,
            trimTwoSpaceLineEndings = trimTwoSpaceLineEndingsSetting ?: false,
            trimWhitespaceInCodeBlocks = trimWhitespaceInCodeBlocksSetting ?: false,
        )
        val blank = if (separateTitle) title.isBlank() && separateBody.isBlank() else firstLineBody.isBlank()
        return EditorSnapshot(derivedTitle, content, blank, cursor)
    }

    val opening = remember(settingsLoaded, separateTitle) {
        snapshotOf(initialTitle, initialSeparateBody, initialFirstLineBody, 0)
    }

    fun liveSnapshot(): EditorSnapshot {
        val live = snapshotOf(
            titleState.text.toString(),
            separateBodyState.text.toString(),
            firstLineBodyState.text.toString(),
            bodyState.selection.start,
        )
        // A new card still showing exactly what it opened with (e.g. First line mode's
        // "# Untitled" placeholder) counts as nothing typed: opening the screen alone
        // shouldn't create a card.
        val untouched = cardId == null && live.title == opening.title && live.content == opening.content
        return if (untouched) live.copy(blank = true) else live
    }

    // Changes made elsewhere go into the fields on screen, around what's being written.
    fun showMerged(merged: CardText) {
        if (!separateTitle) {
            firstLineBodyState.mergeIn(merged.content)
            return
        }
        // No title typed: the body holds its own first line, as snapshotOf saves it.
        val split = if (titleState.text.isBlank()) null else splitTitleLine(merged.content, merged.title)
        if (titleState.text.isNotBlank()) titleState.mergeIn(merged.title)
        if (split != null) titleAsHeading = split.asHeading
        separateBodyState.mergeIn(split?.body ?: merged.content)
    }
    fields.snapshot = ::liveSnapshot
    fields.show = ::showMerged

    // Feed every change to the autosaver, once settings are known.
    LaunchedEffect(settingsLoaded) {
        if (!settingsLoaded) return@LaunchedEffect
        if (cardId != null) autosaver.markSaved(opening)
        snapshotFlow { liveSnapshot() }.collect { autosaver.onEdited(it) }
    }

    // App going into the background: the recovery copy now (synchronously; the process may be
    // killed any moment after this), and the real save straight away.
    val lifecycleOwner = LocalLifecycleOwner.current
    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_STOP) {
                autosaver.writeRecoveryNow()
                scope.launch(Dispatchers.Main.immediate) { autosaver.flush() }
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose {
            lifecycleOwner.lifecycle.removeObserver(observer)
            // Leaving by any route other than Done (e.g. a notification navigating elsewhere):
            // this editor's scope is about to be cancelled, so finish the save on the app's.
            autosaver.writeRecoveryNow()
            EditorSaveScope.launch { autosaver.flush() }
        }
    }

    var leaving by remember { mutableStateOf(false) }
    var showDeleteEmptyDialog by remember { mutableStateOf(false) }
    var showLeaveAnywayDialog by remember { mutableStateOf(false) }

    fun finish(savedCardId: String?) {
        if (keepsSession) scope.launch(Dispatchers.Main.immediate) { runCatching { HolderSettings.setEditorSession(context, null) } }
        onDone(savedCardId)
    }

    // An existing card emptied out asks whether to delete it; a new card with nothing in it
    // just goes.
    fun done() {
        if (leaving) return
        leaving = true
        scope.launch(Dispatchers.Main.immediate) {
            val snap = liveSnapshot()
            autosaver.onEdited(snap)
            if (snap.blank && cardId == null) {
                autosaver.discardEmpty()
                leaving = false
                finish(null)
                return@launch
            }
            val saved = autosaver.flush()
            leaving = false
            when {
                !saved -> showLeaveAnywayDialog = true
                // Looked at again: the save may have brought in text written elsewhere.
                liveSnapshot().blank -> showDeleteEmptyDialog = true
                else -> finish(autosaver.cardId)
            }
        }
    }

    fun removeLocksAndFinish() {
        if (leaving) return
        leaving = true
        scope.launch(Dispatchers.Main.immediate) {
            val saved = autosaver.removeLocksAndSave()
            leaving = false
            when {
                !saved -> showLeaveAnywayDialog = true
                liveSnapshot().blank -> showDeleteEmptyDialog = true
                else -> finish(autosaver.cardId)
            }
        }
    }

    val dialogs: @Composable () -> Unit = {
        // The save didn't go through (it keeps retrying in the background meanwhile). Leaving is
        // still safe: the text stays in the recovery copy and is saved when Holder next starts.
        if (showLeaveAnywayDialog) {
            AlertDialog(
                onDismissRequest = { showLeaveAnywayDialog = false },
                title = { Text("Not saved yet") },
                text = {
                    val failed = status as? CardAutosaver.Status.Failed
                    val reason = failed?.message
                    Text(
                        (if (reason != null) "Holder couldn't save this card ($reason). " else "Holder couldn't save this card yet. ") +
                            "Your text is kept on this device and will be saved when Holder can." +
                            if (failed?.locked == true) {
                                "\n\nHolder probably stopped before it finished a change, and left the lock behind. " +
                                    "You can remove the lock. Your cards and history stay as they are."
                            } else {
                                ""
                            },
                    )
                },
                confirmButton = {
                    if ((status as? CardAutosaver.Status.Failed)?.locked == true) {
                        TextButton(onClick = {
                            showLeaveAnywayDialog = false
                            removeLocksAndFinish()
                        }) { Text("Remove lock and save") }
                    }
                    TextButton(onClick = { showLeaveAnywayDialog = false }) { Text("Keep editing") }
                },
                dismissButton = {
                    TextButton(onClick = {
                        showLeaveAnywayDialog = false
                        onDone(currentCardId)
                    }) { Text("Leave") }
                },
            )
        }

        // A card wiped down to nothing -- almost always means "get rid of this", so this offers
        // the delete (to the trash) instead of quietly keeping an empty placeholder. The emptied
        // text is already saved either way, and the card's history has what it was.
        val emptiedCardId = cardId
        if (showDeleteEmptyDialog && emptiedCardId != null) {
            TrashCardDialog(
                projectId = projectId,
                cardId = emptiedCardId,
                cardTitle = initialTitle.ifEmpty { defaultTitle },
                leafTitle = "Delete this empty card?",
                leafMessage = "You have cleared the title and content.",
                leafCancelLabel = "Keep",
                onLeafCancel = {
                    showDeleteEmptyDialog = false
                    finish(currentCardId)
                },
                onDismiss = { showDeleteEmptyDialog = false },
                onTrashed = {
                    showDeleteEmptyDialog = false
                    onDeleted()
                },
                loadChildCount = { writer.countChildren(projectId, emptiedCardId) },
                trash = { children ->
                    autosaver.discardEmpty(children)
                    if (keepsSession) runCatching { HolderSettings.setEditorSession(context, null) }
                },
            )
        }
    }

    return CardEditor(
        separateTitle = separateTitle,
        titleState = titleState,
        bodyState = bodyState,
        defaultTitle = defaultTitle,
        showAiCredit = writtenByAi && revision == initialRevision &&
            (!separateTitle || titleState.text.toString() == initialTitle) &&
            bodyState.text.toString() == (if (separateTitle) initialSeparateBody else initialFirstLineBody),
        capitalizeSentences = !manualCapitalization,
        titleFocusedState = titleFocused,
        status = status,
        cardId = currentCardId,
        leaving = leaving,
        isBlank = { liveSnapshot().blank },
        ensureCardCreated = { autosaver.ensureCreated(liveSnapshot()) },
        done = ::done,
        dialogs = dialogs,
    )
}

@Composable
internal fun AiCredit() {
    Text(
        "Written by AI",
        style = MaterialTheme.typography.labelMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.padding(bottom = 4.dp),
    )
}

/**
 * The editor's fields: the title (in Separate mode) and the body. [compact]: writing with little
 * room, so the title only while it's being written. [showTitle] false hides the title field
 * (the start page's box at rest, before anything is in it).
 */
@Composable
fun ColumnScope.CardEditorFields(
    editor: CardEditor,
    compact: Boolean,
    modifier: Modifier = Modifier,
    autoFocus: Boolean = true,
    bodyPlaceholder: String = "Write here…",
    showTitle: Boolean = true,
    bodyFocusRequester: FocusRequester = remember { FocusRequester() },
) {
    if (editor.showAiCredit) AiCredit()
    if (editor.separateTitle) {
        if (showTitle && (!compact || editor.titleFocused)) OutlinedTextField(
            state = editor.titleState,
            label = { Text("Title") },
            // Previews exactly what leaving this field blank will actually produce -- the same
            // fallback chain the saved title uses -- rather than a generic hint, so there's
            // never a surprise between what's shown here and what gets saved.
            placeholder = {
                Text(titleFromFirstLine(editor.bodyState.text.toString()).ifBlank { editor.defaultTitle })
            },
            lineLimits = TextFieldLineLimits.SingleLine,
            keyboardOptions = sentenceCapitals(editor.capitalizeSentences),
            modifier = Modifier.fillMaxWidth().onFocusChanged { editor.setTitleFocused(it.isFocused) },
        )
    }
    val gap = if (editor.separateTitle && showTitle && !compact) 12.dp else 0.dp
    HolderMarkdownEditor(
        state = editor.bodyState,
        modifier = modifier.fillMaxWidth().weight(1f).padding(top = gap),
        placeholder = bodyPlaceholder,
        autoFocus = autoFocus,
        capitalizeSentences = editor.capitalizeSentences,
        focusRequester = bodyFocusRequester,
    )
}

/** The editor's prompts: a save that hasn't gone through, and a card left empty. */
@Composable
fun CardEditorDialogs(editor: CardEditor) = editor.dialogs()

/** "Saved" / "Saving…" / why it isn't. */
@Composable
fun SaveStatusLine(status: CardAutosaver.Status, modifier: Modifier = Modifier) {
    val (text, color) = when (status) {
        CardAutosaver.Status.Saved -> "Saved" to MaterialTheme.colorScheme.onSurfaceVariant
        CardAutosaver.Status.Pending -> "Saving…" to MaterialTheme.colorScheme.onSurfaceVariant
        is CardAutosaver.Status.Failed -> "Not saved yet, retrying: ${status.message}" to MaterialTheme.colorScheme.error
    }
    Text(text, style = MaterialTheme.typography.labelMedium, color = color, maxLines = 1, modifier = modifier)
}
