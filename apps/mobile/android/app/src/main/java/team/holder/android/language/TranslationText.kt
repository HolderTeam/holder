package team.holder.android.language

// A port of the daemon's daemon/src/translation/TranslationText.cpp, so a page is prepared for
// translation the same way on Android and on the desktop. Keep the two in step.

private const val SOFT_HYPHEN = "­"
private const val MIN_PROSE_WIDTH = 45

/**
 * A translation-only copy of [page] with likely physical line wraps joined, or null when there
 * are none. The extraction stays the text for reading, search and history.
 */
internal fun reflowProse(page: String, language: String): String? {
    val lines = linesWithEndings(page)
    if (lines.size < 2) return null
    val out = StringBuilder(page.length)
    var joined = false
    for (index in lines.indices) {
        val (line, ending) = lines[index]
        val next = lines.getOrNull(index + 1)?.first
        if (next != null && likelyWrap(line, next, language)) {
            joined = true
            // Only a discretionary soft hyphen marks a split word. Ordinary hyphens stay.
            if (line.endsWith(SOFT_HYPHEN)) out.append(line, 0, line.length - SOFT_HYPHEN.length) else out.append(line).append(' ')
        } else {
            out.append(line).append(ending)
        }
    }
    return if (joined) out.toString() else null
}

private fun proseLine(line: String): Boolean =
    line.codePointCount(0, line.length) >= MIN_PROSE_WIDTH && line.count { it == ' ' } >= 4

private fun structured(line: String): Boolean {
    // Indentation, columns and list markers are stronger signals than width.
    if (line.isEmpty() || line.startsWith(' ') || line.any { it in "\t\u000C\u000B|" } || "  " in line) return true
    val first = line.substringBefore(' ')
    if (first == "-" || first == "*" || first == "•") return true
    return (first.endsWith('.') || first.endsWith(')')) && (first.length == 2 || first.first() in '0'..'9')
}

private fun likelyWrap(left: String, right: String, language: String): Boolean {
    if (!proseLine(left) || structured(left) || structured(right)) return false
    val next = right.codePointAt(0)
    // A German noun can start a continuation with a capital. Require running prose on both sides.
    if (!Character.isLowerCase(next) &&
        !(language == "de" && Character.isUpperCase(next) && ". " in left && proseLine(right))
    ) {
        return false
    }
    if (left.endsWith(',') || left.endsWith(SOFT_HYPHEN)) return true
    val end = left.codePointBefore(left.length)
    return Character.isLowerCase(end) || Character.isUpperCase(end)
}

/**
 * [text]'s lines, each with the ending that followed it: CRLF, LF, a bare CR, or nothing for the
 * last line. Joining them gives [text] back exactly.
 */
internal fun linesWithEndings(text: String): List<Pair<String, String>> {
    val out = mutableListOf<Pair<String, String>>()
    var start = 0
    while (true) {
        var end = start
        while (end < text.length && text[end] != '\n' && text[end] != '\r') end++
        if (end == text.length) {
            out += text.substring(start) to ""
            return out
        }
        val ending = if (text.startsWith("\r\n", end)) "\r\n" else text.substring(end, end + 1)
        out += text.substring(start, end) to ending
        start = end + ending.length
    }
}
