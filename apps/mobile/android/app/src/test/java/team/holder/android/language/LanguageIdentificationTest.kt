package team.holder.android.language

import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class LanguageIdentificationTest {
    private fun c(tag: String, confidence: Float) = LanguageCandidate(tag, confidence)

    @Test
    fun blankTextIsNotIdentified() {
        assertNull(identificationSample(""))
        assertNull(identificationSample(" \n\t "))
    }

    @Test
    fun shortTextIsStillAttempted() {
        assertEquals("Merci", identificationSample("  Merci \n"))
        assertEquals("猫", identificationSample("猫"))
    }

    @Test
    fun longTextIsSampledWithoutSplittingASurrogatePair() {
        val text = "a".repeat(4095) + "😀" + "b".repeat(100)
        val sample = identificationSample(text)!!
        assertEquals(4095, sample.length)
        assertEquals("a".repeat(4096), identificationSample("a".repeat(5000)))
    }

    @Test
    fun aLeadingLanguageIsConfidentWithWeakerAlternatives() {
        assertEquals(
            LanguageEstimate.Confident(c("fr", 0.93f), listOf(c("it", 0.15f))),
            interpretLanguages(listOf(c("it", 0.15f), c("fr", 0.93f), c("es", 0.05f))),
        )
    }

    @Test
    fun noClearLeaderIsUncertain() {
        assertEquals(
            LanguageEstimate.Uncertain(listOf(c("es", 0.45f), c("pt", 0.4f))),
            interpretLanguages(listOf(c("pt", 0.4f), c("es", 0.45f))),
        )
    }

    @Test
    fun undeterminedIsUncertainWithNoCandidates() {
        assertEquals(LanguageEstimate.Uncertain(emptyList()), interpretLanguages(listOf(c("und", 1f))))
        assertEquals(LanguageEstimate.Uncertain(emptyList()), interpretLanguages(emptyList()))
    }

    @Test
    fun candidatesAreCappedAndDeduplicatedAfterNormalising() {
        val estimate = interpretLanguages(
            listOf(c("iw", 0.2f), c("he", 0.25f), c("ar", 0.2f), c("fa", 0.15f), c("ur", 0.12f)),
        )
        assertEquals(LanguageEstimate.Uncertain(listOf(c("he", 0.25f), c("ar", 0.2f), c("fa", 0.15f))), estimate)
    }

    @Test
    fun tagsAreNormalisedToBcp47() {
        assertEquals("ja-Latn", normalizeLanguageTag("JA-latn"))
        assertEquals("zh-Hant-TW", normalizeLanguageTag("zh_hant_tw"))
        assertEquals("he", normalizeLanguageTag("iw"))
        assertEquals("id", normalizeLanguageTag("in"))
        assertEquals("fil", normalizeLanguageTag("fil"))
        assertNull(normalizeLanguageTag("und"))
        assertNull(normalizeLanguageTag(""))
    }

    @Test
    fun displayNamesAreReadable() {
        assertEquals("French", languageDisplayName("fr", Locale.UK))
        assertEquals("Japanese (Latin)", languageDisplayName("ja-Latn", Locale.UK))
        assertEquals("Français", languageDisplayName("fr", Locale.FRANCE))
    }
}
