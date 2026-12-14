package team.holder.android.language

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DetectedSourceTest {
    @Test
    fun aDetectedLanguageIsSuggestedEvenWhenItIsThePrimaryLanguage() {
        // With French as the Primary language, a French PDF still suggests French as From.
        val french = LanguageEstimate.Confident(LanguageCandidate("fr", 0.9f), emptyList())
        assertEquals("fr", detectedSource(french))
    }

    @Test
    fun nothingIsSuggestedWhenUnsure() {
        assertNull(detectedSource(LanguageEstimate.Uncertain(listOf(LanguageCandidate("fr", 0.4f)))))
        assertNull(detectedSource(null))
    }
}
