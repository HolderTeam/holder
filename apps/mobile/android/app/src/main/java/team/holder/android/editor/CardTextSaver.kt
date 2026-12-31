package team.holder.android.editor

import team.holder.android.contract.ConflictException
import team.holder.android.contract.NotFoundException
import team.holder.android.titleFromFirstLine

/** A card's text: its title and its body. */
data class CardText(val title: String, val content: String) {
    /** A space being typed at the end of the title isn't a change made elsewhere. */
    internal fun sameAs(other: CardText) = content == other.content && title.trim() == other.title.trim()
}

/** A card as it is stored, and which saved state of it that is. */
data class StoredCard(
    val cardId: String,
    val text: CardText,
    val revision: String,
    val updatedAt: Long = 0,
    val writtenByAi: Boolean = false,
)

/** The text on screen, which can go on changing while an earlier state of it is being saved. */
interface LiveText {
    fun current(): CardText

    /** Shows [merged] in place of [expected]; false, changing nothing, if that isn't the text any more. */
    suspend fun replace(expected: CardText, merged: CardText): Boolean
}

/** Text nobody is changing, such as a recovery copy. */
private class FixedText(private var text: CardText) : LiveText {
    override fun current() = text

    override suspend fun replace(expected: CardText, merged: CardText): Boolean {
        text = merged
        return true
    }
}

/**
 * Saves one card's text without losing changes made elsewhere (issue #944), as the desktop's
 * EditorSaveController does. Text is saved from [revision], the state of the card it was written
 * from. If the card has changed since, both changes are merged, and what came in is merged into the
 * live text too; if they clash, the other version is kept as a conflict copy.
 *
 * [revision] only advances once the live text follows from the new one. After a failure the old one
 * stays, and saving again merges from there. Calls must not overlap.
 */
class CardTextSaver(
    private val writer: CardWriter,
    private val projectId: String,
    private val cardId: String,
    revision: String,
) {
    var revision: String = revision
        private set

    /** Whether the last save showed the card's text as it is stored, with nothing typed on top. */
    var showedStored = false
        private set

    /**
     * Saves [sent]. [baseContent] is the body it was changed from, whose first line shows whether the
     * title changed too; null sends the title as it is.
     * Returns the card as stored, which can hold more than was sent.
     */
    suspend fun save(sent: CardText, baseContent: String?, live: LiveText = FixedText(sent)): StoredCard {
        val onlyChangedTitle = baseContent != null
        var stored = try {
            writer.update(projectId, cardId, withChangedTitle(sent, baseContent), revision)
        } catch (_: ConflictException) {
            keepBoth(sent, null, onlyChangedTitle)
        }
        // The text the live text was typed on top of.
        var followed = sent
        showedStored = false
        while (!stored.text.sameAs(followed)) {
            val typed = live.current()
            val merged = if (typed.sameAs(followed)) stored.text else merge(followed, typed, stored.text)
            if (merged != null) {
                if (live.replace(typed, merged)) {
                    showedStored = typed.sameAs(followed)
                    break
                }
            } else if (live.current() == typed) {
                // What was typed since clashes with what came in.
                stored = keepBoth(typed, stored, onlyChangedTitle)
                followed = typed
            }
        }
        revision = stored.revision
        return stored
    }

    /** [text], with an empty title, which keeps the card's own, unless the line its title comes from
     * changed. Another app can rename a card without changing its body, and sending the title in the
     * body then would undo that. */
    private fun withChangedTitle(text: CardText, baseContent: String?) =
        if (baseContent != null && titleFromFirstLine(text.content) == titleFromFirstLine(baseContent)) {
            text.copy(title = "")
        } else {
            text
        }

    /** Saves [text] and keeps the version it replaces, by default the one there now. The card has that
     * version's title, so that is what the title is compared with. */
    private suspend fun keepBoth(text: CardText, versionToReplace: StoredCard?, onlyChangedTitle: Boolean): StoredCard {
        var replaced = versionToReplace
        var attemptsLeft = KEEP_BOTH_ATTEMPTS
        while (true) {
            val replacing = replaced
                ?: (writer.read(projectId, cardId) ?: throw NotFoundException("the card is no longer there"))
            try {
                val toSend = withChangedTitle(text, replacing.text.content.takeIf { onlyChangedTitle })
                return writer.keepBoth(projectId, cardId, toSend, replacing.revision)
            } catch (error: ConflictException) {
                if (--attemptsLeft == 0) throw error
                // It changed again since it was read, so keep the version there now instead.
                replaced = null
            }
        }
    }

    private suspend fun merge(base: CardText, mine: CardText, theirs: CardText): CardText? {
        // A card's title can differ from its first line, so that alone is no sign of a change elsewhere.
        val sameLineElsewhere = titleFromFirstLine(theirs.content) == titleFromFirstLine(base.content)
        val title = when {
            mine.title == base.title -> theirs.title
            sameLineElsewhere || theirs.title == base.title || theirs.title == mine.title -> mine.title
            else -> return null
        }
        return writer.merge(base.content, mine.content, theirs.content)?.let { CardText(title, it) }
    }

    private companion object {
        const val KEEP_BOTH_ATTEMPTS = 3
    }
}
