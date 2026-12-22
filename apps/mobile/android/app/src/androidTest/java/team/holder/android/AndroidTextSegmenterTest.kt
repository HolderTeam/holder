package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.SegmentRequest
import team.holder.android.contract.Span
import team.holder.android.contract.Text
import team.holder.android.contract.TokenKind
import team.holder.android.contract.TokenizeRequest
import team.holder.android.contract.TokenizeRequestScheme
import team.holder.android.text.AndroidTextSegmenter

/** Android's ICU divides text for core, by UTF-8 byte offsets. */
@RunWith(AndroidJUnit4::class)
class AndroidTextSegmenterTest {
    private fun pieces(text: String, spans: List<Span>): List<String> {
        val bytes = text.toByteArray(Charsets.UTF_8)
        return spans.map { String(bytes, it.start, it.end - it.start, Charsets.UTF_8) }
    }

    @Test
    fun androidsIcuDividesTextThroughCore() {
        AndroidTextSegmenter.register()
        val text = "  Café au lait? It's 3.50 😀 today.\n"
        val result = Text.segment(SegmentRequest(text, null))
        assertTrue(result.segmenter, result.segmenter.startsWith("icu "))
        assertEquals(
            listOf("Café", "au", "lait", "?", "It's", "3.50", "😀", "today", "."),
            pieces(text, result.tokens),
        )
        assertEquals(listOf("Café au lait?", "It's 3.50 😀 today."), pieces(text, result.sentences))
    }

    @Test
    fun androidsIcuDividesLanguagesWrittenWithoutSpaces() {
        AndroidTextSegmenter.register()
        // The dictionaries decide where the words fall; their exact choice may change by version.
        for (text in listOf("今日は晴れです。", "สวัสดีครับ", "我们去北京")) {
            assertTrue(text, Text.segment(SegmentRequest(text, "ja")).tokens.size > 1)
        }
    }

    @Test
    fun androidsIcuKeepsEachEmojiSequenceWholeAndCoreGivesKinds() {
        AndroidTextSegmenter.register()
        // As the daemon's ICU and core's own segmenter divide them, a tag-sequence flag included.
        val england = "\uD83C\uDFF4\uDB40\uDC67\uDB40\uDC62\uDB40\uDC65\uDB40\uDC6E\uDB40\uDC67\uDB40\uDC7F"
        val text = "I ❤️ those 👍🏽 🇬🇧 $england 👨‍👩‍👧 😀 1️⃣!?"
        assertEquals(
            listOf("I", "❤️", "those", "👍🏽", "🇬🇧", england, "👨‍👩‍👧", "😀", "1️⃣", "!", "?"),
            pieces(text, Text.segment(SegmentRequest(text, null)).tokens),
        )
        val kinds = Text.tokenize(TokenizeRequest(text, null, TokenizeRequestScheme.SEGMENTS)).tokens.map { it.kind }
        assertEquals(
            listOf(TokenKind.WORD, TokenKind.EMOJI, TokenKind.WORD, TokenKind.EMOJI, TokenKind.EMOJI,
                TokenKind.EMOJI, TokenKind.EMOJI, TokenKind.EMOJI, TokenKind.EMOJI, TokenKind.PUNCTUATION,
                TokenKind.PUNCTUATION),
            kinds,
        )
    }

    @Test
    fun androidsIcuDividesEmojiSymbolsAndOtherNumbersFromWordsAsCoreDoes() {
        AndroidTextSegmenter.register()
        for ((text, expected) in listOf(
            "shoes❤️ love😀you" to listOf("shoes", "❤️", "love", "😀", "you"),
            "#hashtag @name" to listOf("#", "hashtag", "@", "name"),
            "C++ C# word™" to listOf("C", "+", "+", "C", "#", "word", "™"),
            "x² 10² H₂O" to listOf("x", "²", "10", "²", "H", "₂", "O"),
            "½cup ①②" to listOf("½", "cup", "①", "②"),
            "a٣b ३४ Ⅻth" to listOf("a٣b", "३४", "Ⅻth"),
        )) {
            assertEquals(text, expected, pieces(text, Text.segment(SegmentRequest(text, null)).tokens))
        }
    }

    @Test
    fun coreDividesEachKeycapAndroidsIcuJoinsToItsNeighbours() {
        AndroidTextSegmenter.register()
        val text = "1️⃣2️⃣ Running1️⃣RUNS 12.3️⃣ \u0600 x"
        assertEquals(
            listOf("1️⃣", "2️⃣", "Running", "1️⃣", "RUNS", "12", ".", "3️⃣", "\u0600", "x"),
            pieces(text, Text.segment(SegmentRequest(text, null)).tokens),
        )
    }

    @Test
    fun aMalformedLanguageTagGivesTheRootLocaleAsInTheDaemon() {
        AndroidTextSegmenter.register()
        val text = "Mr. Smith left."
        // Well-formed, the tag turns on ICU's abbreviations; malformed, it's ignored entirely.
        assertEquals(listOf(text), pieces(text, Text.segment(SegmentRequest(text, "en-u-ss-standard")).sentences))
        assertEquals(
            listOf("Mr.", "Smith left."),
            pieces(text, Text.segment(SegmentRequest(text, "en-u-ss-standard-@")).sentences),
        )
    }
}
