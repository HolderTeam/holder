package team.holder.android.resource

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.TranslationPage

class AttachmentTranslationTest {
    @Test
    fun aFrenchDocumentIsTranslatedPageByPage() {
        val plan = planPageLanguages(listOf("Bonjour", "Au revoir"), listOf("fr", "fr"), "en")
        assertEquals(PageLanguages("fr", listOf("fr", "fr")), plan)
    }

    @Test
    fun pagesAlreadyInTheTargetAndBlankPagesAreKept() {
        val plan = planPageLanguages(listOf("Bonjour", "", "Hello there"), listOf("fr", null, "en"), "en")
        assertEquals(PageLanguages("fr", listOf("fr", null, null)), plan)
    }

    @Test
    fun aPageNotIdentifiedTakesTheDocumentsLanguage() {
        val plan = planPageLanguages(listOf("Bonjour tout le monde", "OK"), listOf("fr", null), "en")
        assertEquals(PageLanguages("fr", listOf("fr", "fr")), plan)
    }

    @Test
    fun theSourceIsTheLanguageOfMostOfTheText() {
        val plan = planPageLanguages(listOf("Guten Tag", "Bonjour à tous, comment allez-vous ?"), listOf("de", "fr"), "en")
        assertEquals("fr", plan?.source)
        assertEquals(listOf("de", "fr"), plan?.pages)
    }

    @Test
    fun nothingToDoWhenTheDocumentIsInTheTarget() {
        assertNull(planPageLanguages(listOf("Hello", "World"), listOf("en", null), "en"))
    }

    @Test
    fun nothingToDoWhenNoLanguageWasIdentified() {
        assertNull(planPageLanguages(listOf("1234", ""), listOf(null, null), "en"))
    }

    @Test
    fun runsOfPagesInOneLanguageAreTranslatedTogether() = runBlocking {
        val pages = listOf("un", "deux", "three", "vier").mapIndexed { index, text -> ExtractionPage(index + 1, text) }
        val calls = mutableListOf<Pair<List<Int>, String>>()
        val result = translateByLanguage(pages, listOf("fr", "fr", null, "de")) { run, language ->
            calls += run.map { it.pageNumber } to language
            run.map { TranslationPage(it.pageNumber, "${it.text} ($language)") }
        }
        assertEquals(listOf(listOf(1, 2) to "fr", listOf(4) to "de"), calls)
        assertEquals(
            listOf("un (fr)", "deux (fr)", "three", "vier (de)"),
            result.map { it.text },
        )
        assertEquals(listOf(1, 2, 3, 4), result.map { it.sourcePageNumber })
    }
}
