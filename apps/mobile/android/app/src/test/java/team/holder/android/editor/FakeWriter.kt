package team.holder.android.editor

import team.holder.android.contract.ConflictException
import team.holder.android.contract.RepositoryLockedException
import team.holder.android.contract.TrashCardChildren

/** Stands in for libholder: one card, and scripted trouble. */
internal class FakeWriter : CardWriter {
    val calls = mutableListOf<String>()
    var failNext = 0
    var failTags = 0
    var locked = false
    private var created = 0

    private fun maybeFail() {
        if (locked) throw RepositoryLockedException("index.lock exists")
        if (failNext > 0) {
            failNext--
            throw IllegalStateException("backend unavailable")
        }
    }

    override suspend fun create(projectId: String, title: String, content: String, parentCardId: String?): StoredCard {
        maybeFail()
        calls += "create: $content"
        return store("new-${++created}", CardText(title, content))
    }

    /** What the card holds, with a revision that goes up with every change. */
    var text = CardText("Original", "Original")
    var revision = 1
    /** Each card's content instead, by ID; null for a card that isn't there. */
    var cards: ((cardId: String) -> String?)? = null
    /** Runs while a save is under way: typing, or a change made elsewhere. */
    var duringSave: (() -> Unit)? = null
    /** The text an update leaves in the card instead of what it was sent, as after a merge. */
    var mergedInto: String? = null
    var clashes = 0
    var keepBothClashes = 0
    var failMerge = false
    var merges: (base: String, mine: String, theirs: String) -> String? = { _, _, _ -> null }
    val bases = mutableListOf<String>()

    private fun store(cardId: String, newText: CardText): StoredCard {
        text = newText.copy(title = newText.title.ifEmpty { text.title })
        return StoredCard(cardId, text, "r${++revision}")
    }

    override suspend fun read(projectId: String, cardId: String): StoredCard? =
        (if (cards == null) text.content else cards!!(cardId))?.let { StoredCard(cardId, text.copy(content = it), "r$revision") }

    override suspend fun update(projectId: String, cardId: String, text: CardText, baseRevision: String): StoredCard {
        maybeFail()
        duringSave?.also { duringSave = null }?.invoke()
        bases += baseRevision
        if (clashes > 0) {
            clashes--
            throw ConflictException("changed elsewhere")
        }
        calls += "update $cardId: ${text.content}"
        return store(cardId, text.copy(content = mergedInto ?: text.content)).also { mergedInto = null }
    }

    override suspend fun keepBoth(projectId: String, cardId: String, text: CardText, replacedRevision: String): StoredCard {
        if (keepBothClashes > 0) {
            keepBothClashes--
            revision++
            throw ConflictException("changed again")
        }
        calls += "keep both $cardId, replacing $replacedRevision: ${text.content}"
        return store(cardId, text)
    }

    override suspend fun merge(base: String, mine: String, theirs: String): String? {
        if (failMerge) throw IllegalStateException("no merge")
        return merges(base, mine, theirs)
    }

    override suspend fun addTag(projectId: String, cardId: String, tag: String) {
        if (locked) throw RepositoryLockedException("index.lock exists")
        if (failTags > 0) {
            failTags--
            throw IllegalStateException("backend unavailable")
        }
        calls += "tag $cardId: $tag"
    }

    override suspend fun countChildren(projectId: String, cardId: String): Int = 0

    override suspend fun trash(
        projectId: String,
        cardId: String,
        children: TrashCardChildren,
    ) {
        calls += "trash $cardId"
    }

    override suspend fun clearLocks(projectId: String) {
        calls += "clear locks $projectId"
        locked = false
    }
}
