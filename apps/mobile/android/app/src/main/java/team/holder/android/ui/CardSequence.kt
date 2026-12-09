package team.holder.android.ui

import team.holder.android.HolderCard
import team.holder.android.HolderCardNeighbours
import team.holder.android.HolderCardRef

/** The four ordering-based connections shown for a card, alongside its explicit links:
 * Next/Previous walk the whole project by last-modified time; Follows/Precedes walk Flowboard's
 * sort_key-ordered siblings (which defaults to creation order until someone drags cards around
 * on desktop -- Android has no reorder UI of its own). Follows is dropped when it's the same
 * card as Next, and Precedes when it's the same as Previous: the two orderings frequently
 * agree (a freshly appended sibling is often also the most recently touched card), so without
 * deduping, an untouched project would show every card connected to itself under two labels. */
data class CardSequenceLinks(
    val next: HolderCardRef?,
    val previous: HolderCardRef?,
    val follows: HolderCardRef?,
    val precedes: HolderCardRef?,
)

/** The links for a card from its [neighbours], as core gives them (issue #720). */
fun cardSequenceLinks(neighbours: HolderCardNeighbours): CardSequenceLinks = CardSequenceLinks(
    next = neighbours.newer,
    previous = neighbours.older,
    follows = neighbours.nextSibling?.takeIf { it.cardId != neighbours.newer?.cardId },
    precedes = neighbours.previousSibling?.takeIf { it.cardId != neighbours.older?.cardId },
)

fun HolderCard.toRef() = HolderCardRef(cardId, title)

/** parentCardId's children (or, when null, every root card in the project), in Holder's
 * canonical sibling order: sort_key ascending, then card ID ascending for equal keys. That is
 * the order core lists cards in (`ORDER BY sort_key ASC, card_id ASC`) and the order its move
 * resolver uses (`card_tree_less`), so the sibling shown beside a card is the one Move Up/Down
 * swaps it with, even on older or imported data where sort keys tie (issue #102). Card IDs are
 * ASCII, so String comparison here matches core's byte order. The single source of truth for
 * sibling order on Android: Board, [cardSequenceLinks]'s Follows/Precedes and the swipe deck
 * (see CardViewPagerScreen) all walk this same list. */
fun sortKeyOrderedSiblings(parentCardId: String?, allCards: List<HolderCard>): List<HolderCard> =
    allCards
        .filter { it.parentCardId == parentCardId }
        .sortedWith(compareBy<HolderCard> { it.sortKey }.thenBy { it.cardId })

/** Every card in the project, last modified first: the plain card list's order, as on Desktop.
 * sort_key only orders siblings, so across a whole project it reads as no order at all. Ties
 * (cards saved in the same second) fall back to card ID, so the order is stable. */
fun lastModifiedFirst(allCards: List<HolderCard>): List<HolderCard> =
    allCards.sortedWith(compareByDescending<HolderCard> { it.updatedAt }.thenBy { it.cardId })

/** The orders the plain card list (Board view off) can show, chosen from its top bar and
 * remembered on this device. Board view always uses [sortKeyOrderedSiblings]. */
enum class CardListOrder(val label: String) {
    LAST_MODIFIED("Last modified"),
    CREATED("Created"),
    TITLE("Title"),
}

/** Every card in the project in [order]. Last modified and Created put the newest first; Title
 * runs A to Z, ignoring case. Ties fall back to card ID, so the order is stable. */
fun plainListOrder(order: CardListOrder, allCards: List<HolderCard>): List<HolderCard> = when (order) {
    CardListOrder.LAST_MODIFIED -> lastModifiedFirst(allCards)
    CardListOrder.CREATED ->
        allCards.sortedWith(compareByDescending<HolderCard> { it.createdAt }.thenBy { it.cardId })
    CardListOrder.TITLE ->
        allCards.sortedWith(compareBy<HolderCard, String>(String.CASE_INSENSITIVE_ORDER) { it.title }.thenBy { it.cardId })
}

/** Where [cardId] sits within its own [deck] -- the page a swipeable card-navigation pager
 * should open on. Falls back to the first page if [cardId] is somehow missing from [deck],
 * which shouldn't happen in practice: a deck from [deckAfterReload] always includes its card. */
fun initialDeckPage(cardId: String, deck: List<HolderCard>): Int =
    deck.indexOfFirst { it.cardId == cardId }.coerceAtLeast(0)

fun cardSequenceLinks(cardId: String, parentCardId: String?, allCards: List<HolderCard>): CardSequenceLinks {
    val byRecency = allCards.sortedByDescending { it.updatedAt }
    val recencyIndex = byRecency.indexOfFirst { it.cardId == cardId }
    val next = recencyIndex.takeIf { it >= 0 }?.let { byRecency.getOrNull(it - 1) }
    val previous = recencyIndex.takeIf { it >= 0 }?.let { byRecency.getOrNull(it + 1) }

    val bySortKey = sortKeyOrderedSiblings(parentCardId, allCards)
    val sortKeyIndex = bySortKey.indexOfFirst { it.cardId == cardId }
    // Higher sort_key comes after (newer/"follows"); lower comes before (older/"precedes").
    val newerSibling = sortKeyIndex.takeIf { it >= 0 }?.let { bySortKey.getOrNull(it + 1) }
    val olderSibling = sortKeyIndex.takeIf { it >= 0 }?.let { bySortKey.getOrNull(it - 1) }

    return cardSequenceLinks(HolderCardNeighbours(
        newer = next?.toRef(),
        older = previous?.toRef(),
        nextSibling = newerSibling?.toRef(),
        previousSibling = olderSibling?.toRef(),
    ))
}

/** What a swipe deck should show after its cards were reloaded: [deck], opened on [cardId]. */
data class DeckAfterReload(val deck: List<HolderCard>, val cardId: String)

/**
 * Keeps a swipe deck on the same card, by identity, when its project's cards are reloaded --
 * after a sync brought changes from another device, say (issue #104). [shownCardId] is the card
 * on screen; [previousDeck] the deck it was in.
 *
 * - Still there: its deck as it is now, wherever it now lives (moved under another parent, it
 *   is shown among its new siblings).
 * - Gone (deleted, trashed, or under a parent that's gone): the nearest card after it in
 *   [previousDeck] that's still under the same parent, then the nearest before it; failing
 *   that, the nearest one still there at all.
 * - Null when nothing in [previousDeck] is left, and the caller leaves the deck.
 *
 * Reads only what it needs (issue #720): [pathOf] gives a card's current path, null when it's
 * gone or unreachable, and [levelOf] the live cards under a parent, in sibling order.
 */
fun deckAfterReload(
    shownCardId: String,
    previousDeck: List<HolderCard>?,
    pathOf: (cardId: String) -> List<Pair<String, String>>?,
    levelOf: (parentCardId: String?) -> List<HolderCard>,
): DeckAfterReload? {
    fun parentIn(path: List<Pair<String, String>>) = path.getOrNull(path.size - 2)?.first
    // The level, if it still holds the card: a change landing between the two reads can move it.
    fun deckOf(cardId: String, parentCardId: String?) =
        levelOf(parentCardId).takeIf { level -> level.any { it.cardId == cardId } }?.let { DeckAfterReload(it, cardId) }

    // Read twice when they disagree: a sync can move the card between the path and the level.
    repeat(2) {
        val path = pathOf(shownCardId) ?: return@repeat
        deckOf(shownCardId, parentIn(path))?.let { return it }
        // Still found but in neither read's level: keep the deck it's in until the sync's own
        // refresh settles it, rather than leaving a card that's still there.
        if (it == 1) previousDeck?.takeIf { deck -> deck.any { c -> c.cardId == shownCardId } }
            ?.let { deck -> return DeckAfterReload(deck, shownCardId) }
    }
    val old = previousDeck ?: return null
    val index = old.indexOfFirst { it.cardId == shownCardId }
    val oldParent = old.getOrNull(index)?.parentCardId ?: old.firstOrNull()?.parentCardId
    val nearestFirst = if (index < 0) old.indices.toList() else (index + 1 until old.size) + (index - 1 downTo 0)
    // Still under the same parent: one read of that level answers for every card in the deck.
    if (oldParent == null || pathOf(oldParent) != null) {
        val level = levelOf(oldParent)
        val ids = level.mapTo(HashSet()) { it.cardId }
        nearestFirst.firstOrNull { old[it].cardId in ids }?.let { return DeckAfterReload(level, old[it].cardId) }
    }
    // Moved elsewhere: the nearest still anywhere.
    for (i in nearestFirst) {
        val path = pathOf(old[i].cardId) ?: continue
        deckOf(old[i].cardId, parentIn(path))?.let { return it }
    }
    return null
}

/**
 * Reconciles Board's open folder with reloaded cards (issue #104). Returns the folder to show
 * and its breadcrumb trail of (cardId, title) from the root down. [pathOf] gives a card's
 * current path (null when it's gone or unreachable), so a folder moved or renamed on another
 * device shows its real place and name.
 * When the folder is gone or no longer reachable from the root, falls back to the deepest
 * folder in [breadcrumbs] that still is; to the root (null, empty) when none is.
 */
fun boardPathAfterReload(
    currentParentId: String?,
    breadcrumbs: List<Pair<String, String>>,
    pathOf: (cardId: String) -> List<Pair<String, String>>?,
): Pair<String?, List<Pair<String, String>>> {
    if (currentParentId == null) return null to emptyList()
    pathOf(currentParentId)?.let { return currentParentId to it }
    for ((cardId, _) in breadcrumbs.asReversed()) {
        if (cardId == currentParentId) continue
        pathOf(cardId)?.let { return cardId to it }
    }
    return null to emptyList()
}
