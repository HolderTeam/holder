package team.holder.android.editor

import team.holder.android.contract.NotFoundException

/**
 * Saves every recovery copy left behind by a previous process (issue #447): text typed into the
 * editor that Android took away before the autosave could put it in the card.
 *
 * Run once at a cold start, before any editor is open. Not on an activity recreated from saved
 * state: there the restored editor still holds the same text and saves it itself, and replaying
 * a not-yet-created card's copy as well would create it twice.
 *
 * The replayed text wins over whatever the card holds now, because it's the user's latest
 * typing. The card's previous version stays in its history.
 */
object RecoveryReplay {

    /** What happened to one copy. [cardId] is where the text now lives, if anywhere. */
    data class Outcome(val key: String, val projectId: String, val cardId: String?, val saved: Boolean)

    /** What [read] returns, or null if the card no longer exists. Any other error means the card is
     * still there but can't be read now, so its copy is kept rather than saved as a new card. */
    inline fun contentUnlessGone(read: () -> String): String? =
        try { read() } catch (_: NotFoundException) { null }

    /**
     * @param currentContent the card's stored content, or null if it no longer exists (deleted
     *   or trashed), in which case the text is saved as a new card rather than dropped.
     */
    suspend fun replay(
        store: EditorRecoveryStore,
        writer: CardWriter,
        currentContent: suspend (projectId: String, cardId: String) -> String?,
    ): List<Outcome> = store.all().map { draft ->
        var copy = draft
        val result = runCatching {
            val existing = draft.cardId
            val stored = existing?.let { currentContent(draft.projectId, it) }
            val cardId = when {
                // Only the tag is missing: whatever the card says now stays, or it's gone.
                draft.textSaved -> existing.takeIf { stored != null }
                existing != null && stored != null -> {
                    if (stored != draft.content) writer.update(draft.projectId, existing, draft.title, draft.content)
                    existing
                }
                draft.content.isBlank() && draft.title.isBlank() -> null
                else -> writer.create(draft.projectId, draft.title, draft.content, draft.parentCardId)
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
