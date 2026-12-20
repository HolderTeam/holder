package team.holder.android.text

import android.icu.lang.UCharacter
import android.icu.text.BreakIterator
import android.icu.util.IllformedLocaleException
import android.icu.util.ULocale
import android.icu.util.VersionInfo
import team.holder.android.contract.Segmentation
import team.holder.android.contract.Span
import team.holder.android.contract.TextHosts
import team.holder.android.contract.TextSegmenter

/**
 * Core's text segmenter on Android: Android's own ICU, with its dictionaries, so Chinese,
 * Japanese and Thai divide into words. ICU works in String indices; core wants UTF-8 byte
 * offsets, so every boundary is converted.
 */
object AndroidTextSegmenter : TextSegmenter {

    /** Installs this as core's segmenter for the process. */
    fun register() = TextHosts.registerTextSegmenter(this)

    override fun segment(text: String, language: String?): Segmentation {
        val locale = language?.let(::locale) ?: ULocale.ROOT
        val bytes = utf8Offsets(text)

        val tokens = mutableListOf<Span>()
        val wordBreaks = BreakIterator.getWordInstance(locale).apply { setText(text) }
        var start = wordBreaks.first()
        var end = wordBreaks.next()
        while (end != BreakIterator.DONE) {
            // Every segment that isn't whitespace: words, numbers, punctuation, symbols and emoji.
            trimmed(text, start, end)?.let { (from, to) -> tokens += Span(bytes[from], bytes[to]) }
            start = end
            end = wordBreaks.next()
        }

        val sentences = mutableListOf<Span>()
        val sentenceBreaks = BreakIterator.getSentenceInstance(locale).apply { setText(text) }
        start = sentenceBreaks.first()
        end = sentenceBreaks.next()
        while (end != BreakIterator.DONE) {
            trimmed(text, start, end)?.let { (from, to) -> sentences += Span(bytes[from], bytes[to]) }
            start = end
            end = sentenceBreaks.next()
        }
        return Segmentation("icu ${VersionInfo.ICU_VERSION}", tokens, sentences)
    }

    // The tag as a locale, read strictly as the daemon's ICU reads it: a tag that isn't
    // well-formed gives the root locale, not whatever prefix of it parses.
    private fun locale(tag: String): ULocale = try {
        ULocale.Builder().setLanguageTag(tag).build()
    } catch (_: IllformedLocaleException) {
        ULocale.ROOT
    }

    /** Each String index's UTF-8 byte offset, with one more for the end of [text]. */
    internal fun utf8Offsets(text: String): IntArray {
        val offsets = IntArray(text.length + 1)
        var index = 0
        var bytes = 0
        while (index < text.length) {
            val code = text.codePointAt(index)
            val width = Character.charCount(code)
            offsets[index] = bytes
            // The middle of a surrogate pair is never a boundary; give it the pair's start.
            if (width == 2) offsets[index + 1] = bytes
            bytes += when {
                code < 0x80 -> 1
                code < 0x800 -> 2
                code < 0x10000 -> 3
                else -> 4
            }
            index += width
        }
        offsets[text.length] = bytes
        return offsets
    }

    // [start, end) without the white space around it, or null when it is all white space.
    private fun trimmed(text: String, start: Int, end: Int): Pair<Int, Int>? {
        var from = start
        var to = end
        while (from < to && UCharacter.isUWhiteSpace(text.codePointAt(from))) from += Character.charCount(text.codePointAt(from))
        while (to > from && UCharacter.isUWhiteSpace(text.codePointBefore(to))) to -= Character.charCount(text.codePointBefore(to))
        return if (to > from) from to to else null
    }
}
