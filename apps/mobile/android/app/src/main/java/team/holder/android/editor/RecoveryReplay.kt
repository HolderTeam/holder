package team.holder.android.editor

/**
 * Saves every recovery copy left behind by a previous process (issue #447): text typed into the
 * editor that Android took away before the autosave could put it in the card.
 *
 * Run once at a cold start, before any editor is open. Not on an activity recreated from saved
 * state: there the restored editor still holds the same text and saves it itself, and replaying
 * a not-yet-created card's copy as well would create it twice.
 *
 * The text is saved as the editor would have, from the state of the card it was written from, so
 * changes made to the card since are kept.
 */
object RecoveryReplay {

    /** What happened to one copy. [cardId] is where the text now lives, if anywhere. */
    data class Outcome(val key: String, val projectId: String, val cardId: String?, val saved: Boolean)

    /**
     * Text of a card that no longer exists (deleted or trashed) is saved as a new card rather than
     * dropped. A card that's there but can't be read now keeps its copy for the next start.
     */
    suspend fun replay(
        store: EditorRecoveryStore,
        writer: CardWriter,
    ): List<Outcome> = store.all().map { draft ->
        var copy = draft
        val result = runCatching {
            val existing = draft.cardId
            val stored = existing?.let { writer.read(draft.projectId, it) }
            val cardId = when {
                // Only the tag is missing: whatever the card says now stays, or it's gone.
                draft.textSaved -> existing.takeIf { stored != null }
                existing != null && stored != null -> {
                    if (stored.text.content != draft.content) saveDraft(writer, draft, stored)
                    existing
                }
                draft.content.isBlank() && draft.title.isBlank() -> null
                else -> writer.create(draft.projectId, draft.title, draft.content, draft.parentCardId).cardId
            }
            if (cardId != null && draft.tag != null) {
                if (!draft.textSaved) copy = keepOnlyTag(store, draft, cardId)
                writer.addTag(draft.projectId, cardId, draft.tag)
            }
            cardId
        }
        if (result.isSuccess) {
            runCatching { store.remove(copy.key) }
            runCatching { store.remove(draft.key) }
            Outcome(draft.key, draft.projectId, result.getOrNull(), saved = true)
        } else {
            // Left in place for the next start; never dropped on a failure.
            Outcome(draft.key, draft.projectId, copy.cardId, saved = false)
        }
    }

    /** Saves a copy's text into its card, which holds [stored] now. */
    suspend fun saveDraft(writer: CardWriter, draft: EditorRecoveryStore.Draft, stored: StoredCard): StoredCard =
        CardTextSaver(writer, draft.projectId, stored.cardId, draft.baseRevision ?: stored.revision)
            .save(CardText(draft.title, draft.content), stored.text.content)

    /** Now that the text is in [cardId], keeps the copy only for its tag, where that card's editor
     * looks for it. The old copy is marked first, in case Android stops the app before it's removed.
     * If the new one can't be written the old one goes too: a lost tag is better than the text
     * being saved again, over later edits or as a second card. */
    private fun keepOnlyTag(store: EditorRecoveryStore, draft: EditorRecoveryStore.Draft, cardId: String): EditorRecoveryStore.Draft {
        val copy = draft.copy(key = EditorRecoveryStore.keyFor(draft.projectId, cardId), cardId = cardId, textSaved = true)
        if (copy.key != draft.key) runCatching { store.write(copy.copy(key = draft.key)) }
        val written = runCatching { store.write(copy) }.isSuccess
        if (!written || copy.key != draft.key) runCatching { store.remove(draft.key) }
        return copy
    }
}
