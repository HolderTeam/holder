package team.holder.android.ui

/** Where a suggestion was found: the matched words, with a little of the text either side. */
internal data class MentionExcerpt(val before: String, val match: String, val after: String)

/** The words at [start] until [end], UTF-8 byte offsets into [text] as suggest_card_connections
 * gives them, with up to [context] characters either side from the same line, cut between words, so
 * the card's title heading or the next paragraph never runs in. Null
 * when the offsets don't fit the text, as when the card changed since it was matched. */
internal fun mentionExcerpt(text: String, start: Int, end: Int, context: Int = 40): MentionExcerpt? {
    val bytes = text.encodeToByteArray()
    if (start < 0 || end <= start || end > bytes.size) return null
    val from = bytes.decodeToString(0, start).length
    val to = from + bytes.decodeToString(start, end).length
    if (to > text.length) return null
    fun oneLine(part: String) = part.replace(Regex("\\s+"), " ")
    val lineStart = text.lastIndexOf('\n', from - 1) + 1
    val lineEnd = text.indexOf('\n', to).let { if (it < 0) text.length else it }
    // Cut where a word starts or ends, so no part word shows.
    var before = text.substring(maxOf(lineStart, from - context), from)
    if (from - context > lineStart) {
        val cut = before.indexOfFirst { it.isWhitespace() }
        before = "…" + if (cut >= 0) before.substring(cut + 1) else before
    }
    var after = text.substring(to, minOf(lineEnd, to + context))
    if (to + context < lineEnd) {
        val cut = after.indexOfLast { it.isWhitespace() }
        after = (if (cut >= 0) after.substring(0, cut) else after) + "…"
    }
    return MentionExcerpt(oneLine(before).trimStart(), oneLine(text.substring(from, to)), oneLine(after).trimEnd())
}

/** Where a card sits, for telling apart cards with the same title: its parents' titles from the
 * top, or "Top level". Null when its place isn't known. [path] ends with the card itself, as
 * HolderNative.cardPath gives it. */
internal fun mentionPlace(path: List<Pair<String, String>>?): String? {
    if (path.isNullOrEmpty()) return null
    val parents = path.dropLast(1).map { it.second.ifBlank { "Untitled" } }
    return if (parents.isEmpty()) "Top level" else parents.joinToString(" › ")
}

/** The start of a card's own text, to tell it from others with the same title: its first line
 * that isn't blank or its title as a heading, cut between words. Null when it has none. */
internal fun mentionOpening(content: String, title: String, limit: Int = 60): String? {
    val heading = Regex("^#{1,6}\\s+")
    val line = content.lineSequence()
        .map { it.trim().replace(heading, "").trim() }
        .firstOrNull { it.isNotEmpty() && !it.equals(title.trim(), ignoreCase = true) }
        ?: return null
    if (line.length <= limit) return line
    val cut = line.substring(0, limit)
    val space = cut.lastIndexOf(' ')
    return (if (space > 0) cut.substring(0, space) else cut).trimEnd() + "…"
}

/** The cards in [cards] that another one matches exactly, by the key given for each, such as
 * title, parent and text: the same card twice, as far as anyone can tell. */
internal fun duplicateCards(cards: Map<String, Any>): Set<String> =
    cards.entries.groupBy({ it.value }, { it.key }).values.filter { it.size > 1 }.flatten().toSet()

/** The suggested tags to show beside those already listed: not on the card, not shown above, and
 * starting with what has been typed, in the order suggested. */
internal fun suggestedTagsToShow(
    suggested: List<String>,
    cardTags: List<String>,
    shown: List<String>,
    input: String,
    limit: Int = 5,
): List<String> = suggested
    .filter { it !in cardTags && it !in shown }
    .filter { input.isBlank() || it.startsWith(input.trim(), ignoreCase = true) }
    .take(limit)

/** A suggested tag's chip: the tag, and how many similar cards carry it when that's why. */
internal fun suggestedTagLabel(tag: String, similarCards: Int): String = when (similarCards) {
    0 -> tag
    1 -> "$tag · 1 similar card"
    else -> "$tag · $similarCards similar cards"
}
