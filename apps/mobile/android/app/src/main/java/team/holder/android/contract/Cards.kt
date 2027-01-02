// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

enum class ListCardsOrder(val value: String) {
    CARD_ID_ASC("card_id_asc"),
    UPDATED_DESC("updated_desc"),
    SORT_KEY_ASC("sort_key_asc"),
    CREATED_DESC("created_desc"),
    TITLE_ASC("title_asc"),
}

enum class ListCardsCardType(val value: String) {
    ANY("any"),
    AI("ai"),
    THREAD("thread"),
    SCRIPT("script"),
}

enum class TrashCardChildren(val value: String) {
    PROMOTE("promote"),
    TRASH_SUBTREE("trash_subtree"),
}

/** Whether this step names the project or a card. */
enum class CardBreadcrumbKind(val value: String) {
    PROJECT("project"),
    CARD("card"),
}

/** The resolution outcome. */
enum class CardReferenceResolveDataStatus(val value: String) {
    RESOLVED("resolved"),
    AMBIGUOUS("ambiguous"),
    NOT_FOUND("not_found"),
}

/** Which cards may match. */
enum class CardReferenceResolveRequestScope(val value: String) {
    LIVE("live"),
    TRASHED("trashed"),
    EITHER("either"),
}

/** The winning match kind returned by the resolver. */
enum class CardReferenceCandidatesRequestMatchKind(val value: String) {
    ID_PREFIX("id_prefix"),
    EXACT_TITLE("exact_title"),
    TITLE_IGNORING_CASE("title_ignoring_case"),
}

/** script for a program, whose first block of Python is its code. Holder makes the other types itself. */
enum class NewCardCardType(val value: String) {
    PLAIN("plain"),
    SCRIPT("script"),
}

/** into makes the card target_card_id's last child; before and after place it beside target_card_id, as its sibling; left and right move it past its previous or next sibling, and past any the main lists leave out, or for an AI card or thread any of another type; to_start and to_end make it the first or last of its siblings; up_level makes it its grandparent's last child. */
enum class CardMoveIntent(val value: String) {
    INTO("into"),
    BEFORE("before"),
    AFTER("after"),
    LEFT("left"),
    RIGHT("right"),
    TO_START("to_start"),
    TO_END("to_end"),
    UP_LEVEL("up_level"),
}

/** Omit for every level; roots selects root cards; a card ID selects its children. */
sealed interface ListCardsParent {
    /** "roots" */
    object Roots : ListCardsParent

    data class CardId(val value: String) : ListCardsParent
}

/** A tag written in a card's content. */
data class TagOccurrence(
    /** The normalized tag. */
    val tag: String,
    /** Inclusive byte offset of the leading # in the content. */
    val byteStart: Long,
    /** Exclusive byte offset after the tag's name. */
    val byteEnd: Long,
)

/** What an AI card was asked, what answered, and how that ended. The answer is the card's content. */
data class CardPrompt(
    /** What was asked. */
    val prompt: String,
    /** The service that answered, or null when it isn't known. */
    val provider: String? = null,
    /** The model that answered, or null when it isn't known. */
    val model: String? = null,
    /** How the run ended: answered; length, filtered or other when the service stopped before the reply was finished; declined when the reply is the model's explanation for not answering; or failed. Null while it runs, or if Holder stopped before it ended. */
    val outcome: String? = null,
    /** Why a failed run failed, in Holder's words. */
    val failure: String? = null,
    /** Holder's details, as JSON, of the changes the reply proposes for a person to review; null when it proposes none. */
    val proposal: String? = null,
)

/** A card, with its content and tags. */
data class Card(
    /** The card's ID. */
    val cardId: String,
    /** The project the card belongs to. */
    val projectId: String,
    /** The card's title. */
    val title: String,
    /** The card's file, relative to the project's root. */
    val relPath: String,
    /** The card's parent; null for a root card. */
    val parentCardId: String? = null,
    /** The card's place among its siblings; lower comes first. */
    val sortKey: Double,
    /** When the card was created. */
    val createdAt: Long,
    /** When the card was last changed. */
    val updatedAt: Long,
    /** When the card was moved to the trash; null when it is not in the trash. */
    val deletedAt: Long? = null,
    /** What kind of card this is: null for a plain card, ai for a prompt and its reply, thread for the parent of a conversation's cards, and script for a program. It is set when the card is made. A newer Holder may write others: show such a card, but don't offer to edit it. */
    val cardType: String? = null,
    /** The card's body. */
    val content: String,
    /** Which saved state of the card this is. Send it as base_revision when changing the title or content. */
    val revision: String,
    /** The card's normalized tags: those Holder keeps with the card, and those written in its content. Tags written in an AI card's or a thread's content don't count, as nobody chose them. */
    val tags: List<String>,
    /** Each tag written in the content that counts as the card's, in order. */
    val tagOccurrences: List<TagOccurrence>,
    /** The tags remove_card_tag would take off the card: those not written in its content. A tag written in the content stays until the content is edited. */
    val removableTags: List<String>,
    /** The prompt behind the card's content; null for a card with none, such as a plain one. */
    val prompted: CardPrompt? = null,
    /** Whether the title and body still match text credited to an assistant. An attribution, never a permission. */
    val writtenByAi: Boolean,
)

/** Everything about a card except its content. */
data class CardMetadata(
    /** The card's ID. */
    val cardId: String,
    /** The project the card belongs to. */
    val projectId: String,
    /** The card's title. */
    val title: String,
    /** The card's file, relative to the project's root. */
    val relPath: String,
    /** The card's parent; null for a root card. */
    val parentCardId: String? = null,
    /** The card's place among its siblings; lower comes first. */
    val sortKey: Double,
    /** When the card was created. */
    val createdAt: Long,
    /** When the card was last changed. */
    val updatedAt: Long,
    /** When the card was moved to the trash; null when it is not in the trash. */
    val deletedAt: Long? = null,
    /** What kind of card this is: null for a plain card, ai for a prompt and its reply, thread for the parent of a conversation's cards, and script for a program. It is set when the card is made. A newer Holder may write others: show such a card, but don't offer to edit it. */
    val cardType: String? = null,
)

/** One project or live card in a card's path from its project root. */
data class CardBreadcrumb(
    /** Whether this step names the project or a card. */
    val kind: CardBreadcrumbKind,
    /** The project or card ID. */
    val id: String,
    /** The project or card title. */
    val title: String,
)

/** Just enough to name a card, as in a reference or a backlink. */
data class CardSummary(
    /** The card's ID. */
    val cardId: String,
    /** The card's title. */
    val title: String,
    /** When the card was moved to the trash; null when it is not in the trash. */
    val deletedAt: Long? = null,
)

/** The cards around a live card: edited just before and after it, and beside it among its siblings. */
data class CardNeighbours(
    /** The live card in the project edited next after this one; null when this one was edited last. Cards edited in the same second are ordered by card ID. */
    val newer: CardSummary? = null,
    /** The live card in the project edited just before this one; null when this one was edited first. */
    val older: CardSummary? = null,
    /** The live sibling after this one, in sibling order; null when it is the last. */
    val nextSibling: CardSummary? = null,
    /** The live sibling before this one, in sibling order; null when it is the first. */
    val previousSibling: CardSummary? = null,
)

/** A card that matches a reference. */
data class CardReferenceCandidate(
    /** The card's canonical full UUID. */
    val cardId: String,
    /** The card's title. */
    val title: String,
    /** When the card entered Trash, or null while live. */
    val deletedAt: Long? = null,
)

/** A resolved, ambiguous, or absent card reference. */
data class CardReferenceResolveData(
    /** The resolution outcome. */
    val status: CardReferenceResolveDataStatus,
    /** How a reference matched: full_id, id_prefix, exact_title or title_ignoring_case. Absent when no card matched. */
    val matchKind: String? = null,
    /** The matching card for a resolved reference. */
    val card: CardReferenceCandidate? = null,
    /** Two candidate cards for an ambiguous reference. */
    val candidates: List<CardReferenceCandidate>? = null,
)

/** Live candidates ordered by full card ID. */
data class CardReferenceCandidatePage(
    /** The matching cards on this page. */
    val candidates: List<CardReferenceCandidate>,
    /** Offset for the next page, absent when there are no more matches. */
    val nextOffset: Int? = null,
)

/** A card in a listing. */
data class CardListItem(
    /** The card's ID. */
    val cardId: String,
    /** The project the card belongs to. */
    val projectId: String,
    /** The card's title. */
    val title: String,
    /** The card's file, relative to the project's root. */
    val relPath: String,
    /** The card's parent; null for a root card. */
    val parentCardId: String? = null,
    /** The card's place among its siblings; lower comes first. */
    val sortKey: Double,
    /** When the card was created. */
    val createdAt: Long,
    /** When the card was last changed. */
    val updatedAt: Long,
    /** When the card was moved to the trash; null when it is not in the trash. */
    val deletedAt: Long? = null,
    /** What kind of card this is: null for a plain card, ai for a prompt and its reply, thread for the parent of a conversation's cards, and script for a program. It is set when the card is made. A newer Holder may write others: show such a card, but don't offer to edit it. */
    val cardType: String? = null,
    /** The card's live children; present when asked for. */
    val childCount: Int? = null,
    /** The card's body; present when asked for. */
    val content: String? = null,
    /** The revision the content came from; present with it. */
    val revision: String? = null,
    /** What an AI card was asked and how that ended; present with the content, for AI cards only. */
    val prompted: CardPrompt? = null,
)

/** A card's two versions, each now a card. */
data class KeptCardVersions(
    /** The card, with the new text. */
    val card: Card,
    /** A new card holding the version that was replaced; null when the new text is what the card already had. */
    val copyCard: Card? = null,
)

/** The ID a card had, and the one it has in its new project. */
data class MovedCard(
    /** The card's ID in the project it came from, where it is in the trash. */
    val oldCardId: String,
    /** The card's ID in the project it moved to. */
    val newCardId: String,
)

/** A card in its new project, with what came along and what didn't. */
data class CardsMoved(
    /** The card, in the project it moved to. */
    val card: Card,
    /** The card and every card below it, parents before their children. */
    val moved: List<MovedCard>,
    /** The IDs of people the cards were linked to, or who are credited on their attached files. They are only known in the project the cards came from, so those links stayed there. */
    val peopleLeftBehind: List<String>,
    /** How many [[links]] in cards' text no longer find their card, because it is now in another project than the text, or because the other project had a card with that title already. The text is as it was. */
    val textLinksLeftBehind: Int,
)

/** A tag and how many of a project's live cards carry it. */
data class TagCount(
    /** The tag, normalized: in lower case. */
    val tag: String,
    /** The live cards in the project that carry the tag: at least one, or the tag is not listed. */
    val cardCount: Int,
)

/** A reference to resolve among one project's cards. */
data class CardReferenceResolveRequest(
    /** The project to search. */
    val projectId: String,
    /** A full canonical UUID, eligible UUID prefix, or card title. A title matches exactly first, then ignoring case: full Unicode case folding with canonical normalisation, so "straße" finds "Strasse". */
    val reference: String,
    /** Which cards may match. */
    val scope: CardReferenceResolveRequestScope,
)

/** Request a page of live matches for an ambiguous card reference. */
data class CardReferenceCandidatesRequest(
    /** The project to search. */
    val projectId: String,
    /** The reference originally passed to the resolver. */
    val reference: String,
    /** The winning match kind returned by the resolver. */
    val matchKind: CardReferenceCandidatesRequestMatchKind,
    /** The maximum number of candidates on this page. */
    val limit: Int = 8,
    /** The number of matching cards to skip. */
    val offset: Int = 0,
)

/** A card to create. */
data class NewCard(
    /** The card's title. */
    val title: String,
    /** The card's body. */
    val content: String = "",
    /** The card's parent; null or omitted for a root card. */
    val parentCardId: String? = null,
    /** The card's place among its siblings; omit to let Holder choose. */
    val sortKey: Double? = null,
    /** When the card was created, for imports; omit for now. */
    val createdAt: Long? = null,
    /** When the card was last changed, for imports; omit to use created_at. */
    val updatedAt: Long? = null,
    /** Credit an assistant for this card's initial text. */
    val writtenByAi: Boolean = false,
    /** script for a program, whose first block of Python is its code. Holder makes the other types itself. */
    val cardType: NewCardCardType = NewCardCardType.PLAIN,
)

/** Changes to a card. Each field left out keeps its value. */
data class CardUpdate(
    /** The card's new title. */
    val title: String? = null,
    /** The card's new body. */
    val content: String? = null,
    /** The card's new parent; null makes it a root card. */
    val parentCardId: Change<String> = Change.Keep,
    /** The card's new place among its siblings. */
    val sortKey: Double? = null,
    /** When the card was changed, for imports; omit for now. */
    val updatedAt: Long? = null,
    /** The revision the new title or content was written from. Required to change either, unless overwrite is true. */
    val baseRevision: String? = null,
    /** Replace the title and content whatever they are now, losing any change made since they were read. Not with base_revision. */
    val overwrite: Boolean = false,
)

/** New text for a card, and the version of the card it replaces. */
data class CardVersionToKeep(
    /** The revision the new text replaces, which is kept as a separate card. */
    val replacedRevision: String,
    /** The card's new title. Left out, the title stays as it is. */
    val title: String? = null,
    /** The card's new body, which can be empty. */
    val content: String,
)

/** Where to move a card, relative to another card or among its siblings. */
data class CardMove(
    /** into makes the card target_card_id's last child; before and after place it beside target_card_id, as its sibling; left and right move it past its previous or next sibling, and past any the main lists leave out, or for an AI card or thread any of another type; to_start and to_end make it the first or last of its siblings; up_level makes it its grandparent's last child. */
    val intent: CardMoveIntent,
    /** The card to move into, before or after; required for those intents, and ignored by the others. */
    val targetCardId: String? = null,
    /** For left, right, to_start and to_end: the parent among whose children to place it, null for the root cards; omit for its current parent. Ignored by the other intents. */
    val parentCardId: Change<String> = Change.Keep,
)

/** The project a card moves to, and where that project keeps the files attached to it. */
data class CardMoveToProject(
    /** The project to move the card to. */
    val projectId: String,
    /** The storage location, in that project, for the attached files. May be left out when it has only one, or when nothing is attached. */
    val locationId: String? = null,
)

/** A card cannot go where it was asked to: under itself or one of its descendants, beside a card that cannot be its sibling, or up a level from the top. */
class InvalidMoveException(message: String) : ContractException(4220, message)

/** A card's ancestor chain is broken, cyclic or too deep to follow. */
class HierarchyInvalidException(message: String) : ContractException(4092, message)

/** The cards operations of core's C API. Each fails with a [ContractException]. */
object Cards {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Fetch a card.
     * A card in the trash or in another project is not found.
     */
    external fun getCard(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): Card

    /**
     * Fetch a live card's metadata without reading its content.
     * A card in the trash or in another project is not found.
     */
    external fun getCardMetadata(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): CardMetadata

    /**
     * Read a card's metadata in its owning project, including a card in Trash.
     * Embedders use this to keep a card handle usable for restore and purge. It does
     * not read the card's content or expose a cross-project lookup.
     */
    external fun getCardAnyState(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): CardMetadata

    /**
     * Read a live card's path from its project root.
     * The project comes first, then live ancestor cards and the requested card. A missing or trashed
     * card is not found; a broken or cyclic ancestor chain is invalid.
     */
    external fun getCardBreadcrumbs(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): List<CardBreadcrumb>

    /**
     * Read the cards around a live card: edited just before and after it, and beside it among its siblings.
     * Lets a client offer next and previous cards without listing the project. For a card the main views show, these
     * are other cards they show; for an AI card or a thread, others of its type. A missing or trashed card is not
     * found.
     */
    external fun getCardNeighbours(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): CardNeighbours

    /** Resolve a card reference within a project and deletion scope. */
    external fun resolveCardReference(
        contextHandle: Long,
        request: CardReferenceResolveRequest,
    ): CardReferenceResolveData

    /** List live card candidates for a reference, preserving the resolver's winning match kind. */
    external fun listCardReferenceCandidates(
        contextHandle: Long,
        request: CardReferenceCandidatesRequest,
    ): CardReferenceCandidatePage

    /**
     * Page through a project's live cards.
     * By default this is what the main views show: plain cards, and with tag also the AI cards and threads someone
     * gave that tag. Pass card_type for the others, such as a conversation's cards with its ID as parent.
     *
     * Tag result views use updated_desc, which puts the latest card update first and breaks ties by descending card ID.
     * Rebuilding the projection from the same card files preserves this order.
     *
     * Filters combine. Each page reads current data; iterating is not a snapshot.
     */
    external fun listCards(
        contextHandle: Long,
        projectId: String,
        parent: ListCardsParent? = null,
        tag: String? = null,
        order: ListCardsOrder = ListCardsOrder.CARD_ID_ASC,
        limit: Int = 200,
        cursor: String? = null,
        includeContent: Boolean = false,
        includeChildCount: Boolean = false,
        cardType: ListCardsCardType? = null,
    ): Page<CardListItem>

    /**
     * Create a card.
     * Fails with NotFound when the project or the parent does not exist. A parent that is a conversation, an AI
     * card or a script is an InvalidArgument: the main views don't show those, so they wouldn't show the card either.
     */
    external fun createCard(
        contextHandle: Long,
        projectId: String,
        card: NewCard,
    ): Card

    /**
     * Change a card.
     * Each field left out keeps its value, and an update that leaves every field out changes nothing. The title and
     * content are written first, then the parent and place, each as its own change in the project's history. A card
     * in the trash or in another project is not found, and neither is a new parent that does not exist or is in the
     * trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain card, is
     * an InvalidMove.
     *
     * A new title or content needs base_revision, the revision it was written from. When the card has changed since,
     * both changes are merged as Git merges a file, so the card returned may hold more than was sent. Changes to
     * the same lines or lines next to each other, two different new titles, and a revision Holder can't find are a
     * Conflict, and nothing is saved: read the card again and redo the change.
     */
    external fun updateCard(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        update: CardUpdate,
    ): Card

    /**
     * Save a card's new text and keep the version it replaces as a separate card.
     * For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict, and this
     * saves it without losing the other version. The version replaced becomes a new card, the last of the card's
     * siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones. It is a
     * conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on it.
     *
     * Both cards are written as one change in the project's history. When the card is no longer at replaced_revision
     * nothing is written and the error is Conflict: get the card again to see which version would now be replaced.
     */
    external fun keepBothCardVersions(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        version: CardVersionToKeep,
    ): KeptCardVersions

    /**
     * Move a card to the trash.
     * The card and every card that changes with it are written as one change in the project's history. A card already
     * in the trash, or in another project, is not found. A conversation always takes its cards with it, whatever
     * children says. Returns the card as it is in the trash.
     */
    external fun trashCard(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        children: TrashCardChildren = TrashCardChildren.PROMOTE,
    ): Card

    /**
     * Restore a card from the trash.
     * Restores this card only, except that a conversation brings back the cards trashed with it, and a reply brings
     * back its conversation when that is in the trash too. It returns to its
     * parent when that parent is live and reachable, otherwise to its nearest live, reachable ancestor or the top
     * level. Children promoted when it was trashed stay where they are;
     * descendants trashed with it stay in the trash, and come back under it when restored. A card in another
     * project is not found, and one that is not in the trash is a Conflict.
     */
    external fun restoreCard(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): Card

    /**
     * Move a card in its project's hierarchy.
     * When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in the same
     * change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A card in the
     * trash or in another project is not found, and neither is a target or parent that does not exist or is in the
     * trash. A plain card can't go in a conversation or under an AI card, which the main views don't show: that is an
     * InvalidMove. A move that changes nothing writes nothing.
     */
    external fun moveCard(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        move: CardMove,
    ): Card

    /**
     * Move a card, and the cards below it, to another project.
     * They go to the end of that project's top level, with their text, tags, milestones and attached files. Each gets
     * a new ID, and its history there starts now. The originals go to the trash of the project they came from, whose
     * history still has them, so anyone who shares that project can still read them.
     *
     * Links between these cards and others keep working, in both directions. [[Links]] in the text only do so between
     * cards that move together, as they can't lead to another project. Links to people and to conversations
     * with the Assistant stay behind, and so does text read from an attached file, which can be read again.
     *
     * Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project has
     * nowhere to keep it or several places and location_id doesn't say which, or when a script or a
     * conversation with the Assistant is among the cards. Moving a card to the project it is in is an InvalidMove.
     */
    external fun moveCardToProject(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        destination: CardMoveToProject,
    ): CardsMoved

    /**
     * Tag a card.
     * The tag is kept with the card, apart from its content, which is not changed. A card that already carries the
     * tag, kept with it or written in its content, is left as it is. A card in the trash or in another project is
     * not found.
     */
    external fun addCardTag(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        tag: String,
    ): Card

    /**
     * Take a tag off a card.
     * A card that does not carry the tag is left as it is. Holder does not rewrite a card's content, so a tag that
     * is written there is a Conflict, and the card is left as it is. A card in the trash or in another project is
     * not found.
     */
    external fun removeCardTag(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        tag: String,
    ): Card

    /**
     * List a project's tags.
     * Each tag carried by a live card in the project, with how many carry it, by descending count and then by tag.
     */
    external fun listProjectTags(
        contextHandle: Long,
        projectId: String,
    ): List<TagCount>
}
