package team.holder.android.ui

/** Where a suggestion was found: the matched words, with a little of the text either side. */
internal data class MentionExcerpt(val before: String, val match: String, val after: String)

/** The words at [start] until [end], UTF-8 byte offsets into [text] as suggest_card_connections
 * gives them, with up to [context] characters either side, cut between words and on one line. Null
 * when the offsets don't fit the text, as when the card changed since it was matched. */
internal fun mentionExcerpt(text: String, start: Int, end: Int, context: Int = 40): MentionExcerpt? {
    val bytes = text.encodeToByteArray()
    if (start < 0 || end <= start || end > bytes.size) return null
    val from = bytes.decodeToString(0, start).length
    val to = from + bytes.decodeToString(start, end).length
    if (to > text.length) return null
    fun oneLine(part: String) = part.replace(Regex("\\s+"), " ")
    // Cut where a word starts or ends, so no part word shows.
    var before = text.substring(maxOf(0, from - context), from)
    if (from - context > 0) {
        val cut = before.indexOfFirst { it.isWhitespace() }
        before = "…" + if (cut >= 0) before.substring(cut + 1) else before
    }
    var after = text.substring(to, minOf(text.length, to + context))
    if (to + context < text.length) {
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
