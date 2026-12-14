package team.holder.android.resource

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.ContractException
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.NotFoundException
import team.holder.android.contract.TranslationPage
import team.holder.android.language.LanguageCandidate
import team.holder.android.language.LanguageEstimate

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

    @Test
    fun aDownloadThatFinishesWhileTheWaitIsRecordedIsNotMissed() = runBlocking {
        var installed = setOf("en")
        val recorded = mutableListOf<List<String>>()
        val missing = missingLanguages(
            needed = listOf("fr", "en"),
            installed = { installed },
            record = {
                recorded += it
                // French finishes downloading after the first check, before the retry would see a wait.
                installed = installed + "fr"
            },
        )
        assertEquals(emptyList<String>(), missing)
        assertEquals(listOf(listOf("fr")), recorded)
    }

    @Test
    fun aLanguageStillMissingIsWaitedFor() = runBlocking {
        val recorded = mutableListOf<List<String>>()
        val missing = missingLanguages(listOf("fr", "en"), installed = { setOf("en") }, record = { recorded += it })
        assertEquals(listOf("fr"), missing)
        assertEquals(listOf(listOf("fr")), recorded)
    }

    @Test
    fun nothingIsRecordedWhenEveryLanguageIsInstalled() = runBlocking {
        var recorded = false
        val missing = missingLanguages(listOf("fr", "en"), installed = { setOf("en", "fr") }, record = { recorded = true })
        assertTrue(missing.isEmpty())
        assertEquals(false, recorded)
    }

    @Test
    fun aDeletedProjectOrTextIsForgotten() {
        assertEquals(AfterTranslationError.Forget, afterTranslationError(NotFoundException("gone"), 0))
    }

    @Test
    fun aTemporaryErrorIsRetriedThenKeptWaiting() {
        val error = IllegalStateException("model lookup failed")
        assertEquals(AfterTranslationError.Retry, afterTranslationError(error, 0))
        assertEquals(AfterTranslationError.Retry, afterTranslationError(error, TRANSLATION_RETRY_ATTEMPTS - 2))
        assertEquals(AfterTranslationError.Keep, afterTranslationError(error, TRANSLATION_RETRY_ATTEMPTS - 1))
        assertEquals(AfterTranslationError.Retry, afterTranslationError(ContractException(5000, "busy"), 0))
    }

    @Test
    fun aPrimaryLanguageChangeWhileTheWaitIsRecordedQueuesARetry() = runBlocking {
        var retried = false
        retryIfTargetChanged("fr", current = { "de" }) { retried = true }
        assertTrue(retried)
        retried = false
        retryIfTargetChanged("fr", current = { "fr" }) { retried = true }
        assertEquals(false, retried)
    }

    @Test
    fun onlyConfidentPagesAreIdentified() = runBlocking {
        val french = LanguageCandidate("fr", 0.9f)
        val pages = identifyPages(listOf("Bonjour", "", "Hmm")) { text ->
            if (text == "Bonjour") LanguageEstimate.Confident(french, emptyList()) else LanguageEstimate.Uncertain(emptyList())
        }
        assertEquals(listOf("fr", null, null), pages)
    }

    @Test
    fun aFailureToIdentifyIsThrownNotTakenAsAnAnswer() {
        assertThrows(IllegalStateException::class.java) {
            runBlocking { identifyPages(listOf("Bonjour")) { throw IllegalStateException("model unavailable") } }
        }
    }

    @Test
    fun aFailedTranslationWaitsForTheRetryWorker() = runBlocking {
        var waiting = false
        translateOrWait({ throw IllegalStateException("model lookup failed") }) { waiting = true }
        assertTrue(waiting)
    }

    @Test
    fun aTranslationWhoseTextIsGoneDoesNotWait() = runBlocking {
        var waiting = false
        translateOrWait({ throw NotFoundException("gone") }) { waiting = true }
        assertEquals(false, waiting)
        translateOrWait({}) { waiting = true }
        assertEquals(false, waiting)
    }

    @Test
    fun aWaitWhoseLanguagesAreNowInstalledRuns() {
        assertEquals(listOf("a"), waitsToRun(listOf("a" to listOf("fr")), setOf("en", "fr"), everything = false))
    }

    @Test
    fun aWaitStillMissingALanguageIsSkipped() {
        val waits = listOf("a" to listOf("fr", "de"), "b" to listOf("fr"))
        assertEquals(listOf("b"), waitsToRun(waits, setOf("en", "fr"), everything = false))
    }

    @Test
    fun aFailedTranslationWaitingForARetryRuns() {
        val waits = listOf("a" to listOf("de"), "b" to emptyList())
        assertEquals(listOf("b"), waitsToRun(waits, setOf("en"), everything = false))
    }

    @Test
    fun aPrimaryLanguageChangeRunsEveryWait() {
        val waits = listOf("a" to listOf("de"), "b" to listOf("fr"))
        assertEquals(listOf("a", "b"), waitsToRun(waits, setOf("en"), everything = true))
    }

    @Test
    fun nothingWaitingRunsNothing() {
        assertTrue(waitsToRun(emptyList<Pair<String, List<String>>>(), setOf("en"), everything = false).isEmpty())
    }

    @Test
    fun aFailedModelLookupRetriesThenKeepsEveryWait() = runBlocking {
        var forgotten = false
        val lookupFails: suspend () -> List<Pair<String, String>> = { throw IllegalStateException("model lookup failed") }
        assertTrue(runWaitingTranslations(0, lookupFails, { _, _ -> }, { _, _ -> forgotten = true }))
        assertEquals(false, runWaitingTranslations(TRANSLATION_RETRY_ATTEMPTS - 1, lookupFails, { _, _ -> }, { _, _ -> forgotten = true }))
        assertEquals(false, forgotten)
    }

    @Test
    fun eachWaitingTranslationFollowsTheRetryRules() = runBlocking {
        val forgotten = mutableListOf<String>()
        val retry = runWaitingTranslations(
            attempt = 0,
            waits = { listOf("p" to "gone", "p" to "busy", "p" to "fine") },
            translate = { _, extraction ->
                when (extraction) {
                    "gone" -> throw NotFoundException("gone")
                    "busy" -> throw IllegalStateException("busy")
                }
            },
            forget = { _, extraction -> forgotten += extraction },
        )
        assertTrue(retry)
        assertEquals(listOf("gone"), forgotten)
    }
}
