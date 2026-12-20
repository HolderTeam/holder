package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.SegmentRequest
import team.holder.android.contract.Span
import team.holder.android.contract.Text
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
        assertEquals(listOf("Café", "au", "lait", "It's", "3.50", "today"), pieces(text, result.words))
        assertEquals(listOf("Café au lait?", "It's 3.50 😀 today."), pieces(text, result.sentences))
    }

    @Test
    fun androidsIcuDividesLanguagesWrittenWithoutSpaces() {
        AndroidTextSegmenter.register()
        // The dictionaries decide where the words fall; their exact choice may change by version.
        for (text in listOf("今日は晴れです。", "สวัสดีครับ", "我们去北京")) {
            assertTrue(text, Text.segment(SegmentRequest(text, "ja")).words.size > 1)
        }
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
