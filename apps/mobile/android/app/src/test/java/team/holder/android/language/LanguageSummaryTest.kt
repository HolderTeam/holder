package team.holder.android.language

import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Test

class LanguageSummaryTest {
    private fun c(tag: String, confidence: Float) = LanguageCandidate(tag, confidence)

    @Test
    fun confidentShowsTheLanguageAndQuieterAlternatives() {
        assertEquals(
            LanguageSummary("French", "Also possible: Italian, Spanish"),
            summarizeLanguage(LanguageEstimate.Confident(c("fr", 0.8f), listOf(c("it", 0.1f), c("es", 0.1f))), Locale.UK),
        )
        assertEquals(
            LanguageSummary("German", null),
            summarizeLanguage(LanguageEstimate.Confident(c("de", 0.99f), emptyList()), Locale.UK),
        )
    }

    @Test
    fun uncertainSaysSoAndOffersPossibilities() {
        assertEquals(
            LanguageSummary("Not sure", "Possibly Danish, Norwegian or Swedish"),
            summarizeLanguage(LanguageEstimate.Uncertain(listOf(c("da", 0.3f), c("no", 0.3f), c("sv", 0.2f))), Locale.UK),
        )
        assertEquals(
            LanguageSummary("Not sure", "Possibly Danish"),
            summarizeLanguage(LanguageEstimate.Uncertain(listOf(c("da", 0.3f))), Locale.UK),
        )
        assertEquals("Not sure", summarizeLanguage(LanguageEstimate.Uncertain(emptyList()), Locale.UK).headline)
    }

    @Test
    fun proseKeepsWordsAndDropsMarkup() {
        val markdown = """
            # Le marché

            Nous avons **acheté** des [pommes](https://example.com/fruit) et
            du pain. Voir https://example.com/recette pour la suite.

            ```kotlin
            val ignored = "code"
            ```

            - un `inline()` élément
            ![photo](holder://resource/abc)
        """.trimIndent()
        assertEquals(
            "Le marché\nNous avons acheté des pommes et du pain. Voir  pour la suite.\nun  élément",
            cardProse(markdown),
        )
    }

    @Test
    fun proseOfAnEmptyCardIsEmpty() {
        assertEquals("", cardProse(""))
        assertEquals("", cardProse("```\ncode only\n```"))
    }
}
