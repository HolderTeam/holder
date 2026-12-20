package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.SegmentRequest
import team.holder.android.contract.Segmentation
import team.holder.android.contract.Span
import team.holder.android.contract.Text
import team.holder.android.contract.TextHosts
import team.holder.android.contract.TextSegmenter
import team.holder.android.contract.UnexpectedFailureException
import team.holder.android.text.AndroidTextSegmenter

/** Kotlin -> JNI -> core -> JNI -> a Kotlin TextSegmenter, and its result back. */
@RunWith(AndroidJUnit4::class)
class TextSegmenterJniTest {
    private class Recording(private val answer: (String) -> Segmentation) : TextSegmenter {
        var text: String? = null
        var language: String? = null

        override fun segment(text: String, language: String?): Segmentation {
            this.text = text
            this.language = language
            return answer(text)
        }
    }

    // The segmenter is process-wide: give later tests the app's own, as it registers at startup.
    @After
    fun restoreTheAppSegmenter() = AndroidTextSegmenter.register()

    @Test
    fun aKotlinSegmenterDividesTextForCore() {
        // Characters outside the Basic Multilingual Plane must cross JNI intact both ways.
        val text = "héllo 😀 wörld"
        val segmenter = Recording { input ->
            val first = input.substringBefore(' ').toByteArray(Charsets.UTF_8).size
            Segmentation("kotlin 😀", listOf(Span(0, first)), listOf(Span(0, input.toByteArray(Charsets.UTF_8).size)))
        }
        TextHosts.registerTextSegmenter(segmenter)
        val result = Text.segment(SegmentRequest(text, "fr"))
        assertEquals(text, segmenter.text)
        assertEquals("fr", segmenter.language)
        assertEquals("kotlin 😀", result.segmenter)
        assertEquals(listOf(Span(0, 6)), result.tokens)
        assertEquals(listOf(Span(0, text.toByteArray(Charsets.UTF_8).size)), result.sentences)

        Text.segment(SegmentRequest(text, null))
        assertEquals(null, segmenter.language)
    }

    @Test
    fun aSegmenterThatFailsOrGivesBadSpansIsAnUnexpectedFailure() {
        TextHosts.registerTextSegmenter(Recording { error("no segmenter today") })
        assertThrows(UnexpectedFailureException::class.java) { Text.segment(SegmentRequest("a b", null)) }

        TextHosts.registerTextSegmenter(Recording { Segmentation("bad", listOf(Span(0, 100)), emptyList()) })
        assertThrows(UnexpectedFailureException::class.java) { Text.segment(SegmentRequest("a b", null)) }
    }
}
