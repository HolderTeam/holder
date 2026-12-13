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
    fun proseKeepsTableCellsApart() {
        val markdown = "| Fruit | Prix |\n|---|---|\n| Pommes | Deux euros |"
        assertEquals(listOf("Fruit", "Prix", "Pommes", "Deux", "euros"), cardProse(markdown).split(Regex("\\s+")))
        assertEquals(2, cardProse(markdown).lines().size)
    }

    @Test
    fun proseDropsBareWebAndEmailAddresses() {
        assertEquals(
            "Écrivez à  ou voyez  et la page d’accueil.",
            cardProse("Écrivez à marie@example.fr ou voyez www.example.fr et [la page d’accueil](https://example.fr)."),
        )
    }

    @Test
    fun proseKeepsLabelsOfExplicitLinks() {
        assertEquals("intranet et wiki", cardProse("[intranet](https://intranet) et [wiki](http://wiki)"))
    }

    @Test
    fun proseDropsAddressesTheParserSplits() {
        assertEquals("Voir  pour plus.", cardProse("Voir https://example.fr/a*b*c pour plus."))
        assertEquals("Lien  ici.", cardProse("Lien <https://example.fr/page> ici."))
    }

    @Test
    fun anAddressEndsAtANonBreakingSpace() {
        assertEquals("Voir \u00A0Puis continuer.", cardProse("Voir https://exemple.fr\u00A0Puis continuer."))
        assertEquals("Voir \u202F: la suite", cardProse("Voir www.exemple.fr\u202F: la suite"))
        assertEquals("Écrire à \u00A0Marie", cardProse("Écrire à marie@exemple.fr\u00A0Marie"))
    }

    @Test
    fun proseOfAnEmptyCardIsEmpty() {
        assertEquals("", cardProse(""))
        assertEquals("", cardProse("```\ncode only\n```"))
    }
}
