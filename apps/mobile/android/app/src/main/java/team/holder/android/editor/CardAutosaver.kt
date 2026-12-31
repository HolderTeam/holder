package team.holder.android.editor

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.NotFoundException
import team.holder.android.contract.RepositoryLockedException
import team.holder.android.contract.TrashCardChildren

/** Where the autosaver writes cards. An interface so tests can stand in for libholder. */
interface CardWriter {
    suspend fun create(projectId: String, title: String, content: String, parentCardId: String?): StoredCard
    /** The card as it is now; null if there's no such card any more. */
    suspend fun read(projectId: String, cardId: String): StoredCard?
    /** Saves text written from [baseRevision], merged with any change made since. A ConflictException
     * if they clash: nothing is saved then. */
    suspend fun update(projectId: String, cardId: String, text: CardText, baseRevision: String): StoredCard
    /** Saves [text] and keeps the version it replaces as a conflict copy. A ConflictException if the
     * card is no longer at [replacedRevision]. */
    suspend fun keepBoth(projectId: String, cardId: String, text: CardText, replacedRevision: String): StoredCard
    /** Two edits of one text, merged line by line; null if they clash. */
    suspend fun merge(base: String, mine: String, theirs: String): String?
    suspend fun addTag(projectId: String, cardId: String, tag: String)
    suspend fun countChildren(projectId: String, cardId: String): Int
    suspend fun trash(projectId: String, cardId: String, children: TrashCardChildren)
    suspend fun clearLocks(projectId: String)
}

object HolderCardWriter : CardWriter {
    private fun now(projectId: String) = HolderNative.projectToSaveIn(projectId)

    override suspend fun create(projectId: String, title: String, content: String, parentCardId: String?): StoredCard =
        withContext(Dispatchers.IO) { HolderNative.createStoredCard(now(projectId), title, content, parentCardId) }

    override suspend fun read(projectId: String, cardId: String): StoredCard? = withContext(Dispatchers.IO) {
        try { HolderNative.getStoredCard(now(projectId), cardId) } catch (_: NotFoundException) { null }
    }

    override suspend fun update(projectId: String, cardId: String, text: CardText, baseRevision: String): StoredCard =
        withContext(Dispatchers.IO) { HolderNative.updateCard(now(projectId), cardId, text, baseRevision) }

    override suspend fun keepBoth(projectId: String, cardId: String, text: CardText, replacedRevision: String): StoredCard =
        withContext(Dispatchers.IO) { HolderNative.keepBothCardVersions(now(projectId), cardId, text, replacedRevision) }

    override suspend fun merge(base: String, mine: String, theirs: String): String? =
        withContext(Dispatchers.IO) { HolderNative.mergeText(base, mine, theirs) }

    override suspend fun addTag(projectId: String, cardId: String, tag: String) {
        withContext(Dispatchers.IO) { HolderNative.addCardTag(now(projectId), cardId, tag) }
    }

    override suspend fun countChildren(projectId: String, cardId: String): Int =
        withContext(Dispatchers.IO) { HolderNative.countCardChildren(now(projectId), cardId) }

    override suspend fun trash(projectId: String, cardId: String, children: TrashCardChildren) {
        withContext(Dispatchers.IO) { HolderNative.deleteCard(now(projectId), cardId, children) }
    }

    override suspend fun clearLocks(projectId: String) {
        withContext(Dispatchers.IO) { HolderNative.clearGitLocks(now(projectId)) }
    }
}

/** One moment of the editor: what would be saved if the card were saved now. */
data class EditorSnapshot(
    val title: String,
    val content: String,
    /** True when the user has typed nothing at all (no title, no body). */
    val blank: Boolean,
    val cursor: Int,
) {
    val text get() = CardText(title, content)
}

/** The editor's fields, for showing changes made elsewhere in them. */
interface EditorFields {
    /** What would be saved now. Can be ahead of the last [CardAutosaver.onEdited]. */
    fun snapshot(): EditorSnapshot

    /** As [LiveText.replace]. */
    suspend fun replace(expected: CardText, merged: CardText): Boolean
}

/**
 * Saves the editor's text without the user asking (issue #447), the same two layers as the
 * desktop's EditorSaveController:
 *
 *  1. A recovery copy in [store], written synchronously on every change, so no keypress is
 *     lost even if the process dies the next instant. Cheap, local; removed once the same
 *     text is in the card. (The desktop waits 250ms; here Android can kill us at any time.)
 *  2. A real save into the card, [autosaveDelayMs] after typing pauses. That's a normal card
 *     update, so card history groups the run of autosaves into one entry and any earlier
 *     version can be restored from there.
 *
 * A new card (null [initialCardId]) is created by its first save that has any text in it, and
 * given [newCardTag] by the same save: it isn't in the text, so until the card has it the save
 * hasn't succeeded, and the recovery copy keeps it.
 * Saves never overlap; a change during a save is picked up by a follow-up save. A failed save
 * keeps the recovery copy and retries with backoff.
 *
 * A save never replaces a change made elsewhere unseen: see [CardTextSaver].
 */
class CardAutosaver(
    private val scope: CoroutineScope,
    private val writer: CardWriter,
    private val store: EditorRecoveryStore,
    private val projectId: String,
    private val parentCardId: String?,
    initialCardId: String?,
    /** A key restored from saved state, so a recreated editor keeps using the same copy. */
    initialRecoveryKey: String? = null,
    /** The text as it was when the editor opened; equal snapshots aren't saved. */
    initialSaved: EditorSnapshot?,
    newCardTag: String? = null,
    /** The state of the card the editor's text was written from. An existing card needs it. */
    initialRevision: String = "",
    /** Null when nothing is on screen, and the text only comes from [onEdited]. */
    private val fields: EditorFields? = null,
    private val onRevision: (String) -> Unit = {},
    private val onCardCreated: (String) -> Unit = {},
    private val onStatus: (Status) -> Unit = {},
    private val autosaveDelayMs: Long = AUTOSAVE_DELAY_MS,
    private val retryDelaysMs: List<Long> = RETRY_DELAYS_MS,
    private val now: () -> Long = System::currentTimeMillis,
) {
    sealed interface Status {
        data object Saved : Status
        data object Pending : Status
        /** [locked]: Git's lock files are in the way, which [removeLocksAndSave] can clear. */
        data class Failed(val message: String, val locked: Boolean = false) : Status
    }

    var cardId: String? = initialCardId
        private set

    private var textSaver: CardTextSaver? =
        initialCardId?.let { CardTextSaver(writer, projectId, it, initialRevision) }
    private val liveText = object : LiveText {
        override fun current() = checkNotNull(currentSnapshot()).text

        override suspend fun replace(expected: CardText, merged: CardText): Boolean {
            if (fields != null) return fields.replace(expected, merged)
            val now = latest?.takeIf { it.text == expected } ?: return false
            latest = now.copy(title = merged.title, content = merged.content)
            return true
        }
    }

    private val mutex = Mutex()
    private var latest: EditorSnapshot? = null
    private var lastSaved: EditorSnapshot? = initialSaved
    /** Where this editor's recovery copy lives; changes once a new card is created. */
    var recoveryKey: String = initialRecoveryKey
        ?: initialCardId?.let { EditorRecoveryStore.keyFor(projectId, it) }
        ?: EditorRecoveryStore.newCardKey()
        private set
    /** The tag the card still has to be given, if any; a recreated editor finds it in the copy. */
    private var pendingTag: String? =
        if (initialCardId == null) newCardTag else runCatching { store.read(recoveryKey)?.tag }.getOrNull()
    private var saveJob: Job? = null
    private var retryAttempt = 0
    // Set by discardEmpty: the card is gone, so nothing after that may write it again.
    private var discarded = false

    private fun currentSnapshot() = if (latest == null) null else fields?.snapshot() ?: latest

    /** Records [snapshot] as what the card already holds, e.g. the text the editor opened with. */
    fun markSaved(snapshot: EditorSnapshot) {
        lastSaved = snapshot
        if (latest == null) latest = snapshot
    }

    /** Call on every change. Writes the recovery copy now and schedules the save. */
    fun onEdited(snapshot: EditorSnapshot) {
        if (discarded || latest == snapshot) return
        latest = snapshot
        if (sameText(snapshot, lastSaved)) return
        if (cardId == null && snapshot.blank) {
            // A new card with nothing typed (or typed and erased again): nothing to keep.
            saveJob?.cancel()
            runCatching { store.remove(recoveryKey) }
            return
        }
        onStatus(Status.Pending)
        writeRecovery()
        scheduleSave(autosaveDelayMs)
    }

    /**
     * Saves now, returning once the latest text is in the card
     * (or the save failed). For leaving the editor, and for the app going into the background.
     */
    suspend fun flush(): Boolean {
        saveJob?.cancel()
        return saveNow()
    }

    /** Removes the project's Git lock files, because the user asked for it, and saves again. */
    suspend fun removeLocksAndSave(): Boolean {
        // If they can't be removed, the save fails as before and says so.
        runCatching { writer.clearLocks(projectId) }
        return flush()
    }

    /**
     * Makes sure the card exists even with nothing typed yet (attaching a photo to a new card
     * needs a card to attach to). Returns its id, or null if creating it failed.
     */
    suspend fun ensureCreated(snapshot: EditorSnapshot): String? {
        cardId?.let { return it }
        latest = snapshot.copy(blank = false)
        flush()
        return cardId
    }

    /**
     * The recovery copy only, synchronously -- for when the process may die any moment. Already
     * written on every change, so this only re-writes it; kept for the lifecycle hooks.
     */
    fun writeRecoveryNow() {
        if (latest?.let { !sameText(it, lastSaved) || (cardId != null && pendingTag != null) } == true) writeRecovery()
    }

    /**
     * The card should go: it was emptied, or it's a new card that ended up with nothing in it.
     * Trashes it if it was ever created, and drops the recovery copy either way.
     */
    suspend fun discardEmpty(children: TrashCardChildren = TrashCardChildren.PROMOTE) {
        saveJob?.cancel()
        discarded = true
        withContext(NonCancellable) { mutex.withLock {
            try {
                cardId?.let { writer.trash(projectId, it, children) }
            } catch (error: Exception) {
                discarded = false
                throw error
            }
            runCatching { store.remove(recoveryKey) }
        } }
    }

    private fun scheduleSave(delayMs: Long) {
        saveJob?.cancel()
        saveJob = scope.launch {
            delay(delayMs)
            saveNow()
        }
    }

    private fun writeRecovery() {
        if (discarded) return
        val snap = latest ?: return
        // A new card with nothing typed: a copy would come back as an empty card on the next start.
        if (cardId == null && snap.blank) return
        runCatching {
            store.write(
                EditorRecoveryStore.Draft(
                    key = recoveryKey,
                    projectId = projectId,
                    cardId = cardId,
                    parentCardId = parentCardId,
                    title = snap.title,
                    content = snap.content,
                    cursor = snap.cursor,
                    updatedAt = now(),
                    tag = pendingTag,
                    textSaved = cardId != null && sameText(snap, lastSaved),
                    baseRevision = textSaver?.revision,
                ),
            )
        }
    }

    // NonCancellable: a pending save is cancelled freely while it's only waiting, but once it
    // has started writing it must finish -- cancelling after createCard returned but before
    // cardId was recorded would make the next save create a second card.
    private suspend fun saveNow(): Boolean = withContext(NonCancellable) { mutex.withLock {
        if (discarded) return@withLock true
        val snap = currentSnapshot() ?: return@withLock true
        latest = snap
        val textSaved = sameText(snap, lastSaved)
        if (textSaved && (cardId == null || pendingTag == null)) {
            runCatching { store.remove(recoveryKey) }
            onStatus(Status.Saved)
            return@withLock true
        }
        val existing = cardId
        // Nothing typed into a card that doesn't exist yet: nothing to create.
        if (existing == null && snap.blank) return@withLock true
        val result = runCatching {
            if (existing == null) {
                val card = writer.create(projectId, snap.title, snap.content, parentCardId)
                val created = card.cardId
                cardId = created
                textSaver = CardTextSaver(writer, projectId, created, card.revision)
                onRevision(card.revision)
                // The copy so far was keyed as a new card; from now on it's keyed by the card.
                // The old one first learns which card that is: if Android stops the app before it's
                // removed, the next start must not create the card again.
                lastSaved = snap
                writeRecovery()
                val oldKey = recoveryKey
                recoveryKey = EditorRecoveryStore.keyFor(projectId, created)
                if (pendingTag != null || latest != snap) writeRecovery()
                runCatching { store.remove(oldKey) }
                onCardCreated(created)
            } else if (!textSaved) {
                val saver = checkNotNull(textSaver)
                val stored = saver.save(snap.text, lastSaved?.content, liveText)
                onRevision(saver.revision)
                val now = checkNotNull(currentSnapshot())
                latest = now
                lastSaved = when {
                    stored.text.sameAs(snap.text) -> snap
                    // All that's on screen came from the card, even if saving would tidy it a little.
                    saver.showedStored -> now
                    else -> EditorSnapshot(stored.text.title, stored.text.content, blank = false, cursor = 0)
                }
            }
            pendingTag?.let { tag ->
                runCatching { writer.addTag(projectId, checkNotNull(cardId), tag) }
                    .onFailure { throw IllegalStateException("couldn't add #$tag", it) }
                pendingTag = null
            }
        }
        if (result.isSuccess) {
            retryAttempt = 0
            if (sameText(checkNotNull(latest), lastSaved)) {
                runCatching { store.remove(recoveryKey) }
                onStatus(Status.Saved)
            } else {
                // Typing continued during the save: keep the copy current, save again shortly.
                writeRecovery()
                scheduleSave(autosaveDelayMs)
            }
            true
        } else {
            val error = result.exceptionOrNull()
            writeRecovery()
            // Giving a new card its tag wraps what went wrong.
            val locked = generateSequence(error) { it.cause }.any { it is RepositoryLockedException }
            val message = if (locked) "the project is locked by Git" else error?.message
            onStatus(Status.Failed(message ?: error?.let { it::class.java.simpleName } ?: "unknown error", locked))
            val delayMs = retryDelaysMs[retryAttempt.coerceAtMost(retryDelaysMs.lastIndex)]
            retryAttempt++
            scheduleSave(delayMs)
            false
        }
    } }

    private fun sameText(a: EditorSnapshot, b: EditorSnapshot?) =
        b != null && a.title == b.title && a.content == b.content

    companion object {
        /** Same as the desktop editor. */
        const val AUTOSAVE_DELAY_MS = 900L
        val RETRY_DELAYS_MS = listOf(2_000L, 5_000L, 15_000L, 30_000L)
    }
}
