package team.holder.android.resource

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.AttachmentSummary
import team.holder.android.contract.AttachmentTranslation

class AttachmentStatusTest {
    private companion object {
        const val SELF = "p/x"
    }

    private val names = mapOf("fr" to "French", "en" to "English", "de" to "German")
    private fun name(tag: String) = names.getValue(tag)

    private fun translation(id: String, target: String, title: String?, current: Boolean? = true) =
        AttachmentTranslation(
            resourceId = id, targetLanguage = target, sourceLanguage = "fr", title = title,
            processor = "mlkit", automatic = true, sourceIsCurrent = current,
        )

    private fun summary(title: String? = "Horaires", vararg translations: AttachmentTranslation) = AttachmentSummary(
        resourceId = "r", assetId = "a", fileName = "bibliotheque.pdf", mediaType = "application/pdf",
        title = title, pageCount = 12, extractionId = "x", translations = translations.toList(),
    )

    @Test
    fun theRowShowsTheTranslatedTitleWithTheOriginalInBrackets() {
        val text = attachmentRowText(
            summary(translations = arrayOf(translation("t", "en", "Opening hours"))), "bibliotheque.pdf", "en", ::name,
        )
        assertEquals(
            AttachmentRowText("Opening hours (Horaires)", "bibliotheque.pdf · 12 pages", "Text (French) · English"),
            text,
        )
    }

    @Test
    fun textWithoutATitleIsStillListed() {
        val text = attachmentRowText(summary(title = null), "bibliotheque.pdf", "en", ::name)
        assertEquals(AttachmentRowText("bibliotheque.pdf", "12 pages", "Text"), text)
    }

    @Test
    fun translationsOfOlderTextAreLeftOut() {
        val text = attachmentRowText(
            summary(translations = arrayOf(translation("old", "en", "Old hours", current = false))),
            "bibliotheque.pdf", "en", ::name,
        )
        assertEquals(AttachmentRowText("Horaires", "bibliotheque.pdf · 12 pages", "Text"), text)
        assertNull(currentTranslation(summary(translations = arrayOf(translation("old", "en", "Old", current = false))), "en"))
    }

    @Test
    fun thePrimaryLanguageIsListedFirst() {
        val text = attachmentRowText(
            summary(translations = arrayOf(translation("d", "de", "Öffnungszeiten"), translation("e", "en", "Opening hours"))),
            "bibliotheque.pdf", "en", ::name,
        )
        assertEquals("Text (French) · English · German", text.layers)
    }

    @Test
    fun aMissingLanguageComesFirst() {
        assertEquals(
            AttachmentProgress.NeedsLanguages(listOf("fr")),
            attachmentProgress(AttachmentIndexStage.Translating, listOf("fr"), setOf("en"), emptySet(), RetryWork.Running(SELF), SELF),
        )
    }

    @Test
    fun theRetryWorkerShowsAsTranslatingOrQueued() {
        assertEquals(
            AttachmentProgress.Translating,
            attachmentProgress(null, listOf("fr"), setOf("fr", "en"), emptySet(), RetryWork.Running(SELF), SELF),
        )
        assertEquals(
            AttachmentProgress.Queued,
            attachmentProgress(null, emptyList(), setOf("en"), emptySet(), RetryWork.Queued, SELF),
        )
    }

    @Test
    fun anotherAttachmentsTranslationLeavesThisOneQueued() {
        for (other in listOf("p/other", "q/x", null)) {
            assertEquals(
                AttachmentProgress.Queued,
                attachmentProgress(null, listOf("fr"), setOf("fr", "en"), emptySet(), RetryWork.Running(other), SELF),
            )
        }
    }

    @Test
    fun aWaitNothingWillRunHasStopped() {
        assertEquals(AttachmentProgress.Stopped, attachmentProgress(null, emptyList(), setOf("en"), emptySet(), null, SELF))
    }

    @Test
    fun aJustFinishedDownloadStaysQueuedUntilItsRetryShowsUp() {
        assertEquals(
            AttachmentProgress.Queued,
            attachmentProgress(null, listOf("fr"), setOf("fr", "en"), setOf("fr"), null, SELF),
        )
    }

    @Test
    fun noWaitMeansNoProgress() {
        assertNull(attachmentProgress(null, null, setOf("en"), emptySet(), null, SELF))
        assertEquals(
            AttachmentProgress.Reading,
            attachmentProgress(AttachmentIndexStage.Reading, null, setOf("en"), emptySet(), null, SELF),
        )
    }

    @Test
    fun onlyANewlyNeededLanguageOnThisCardIsOffered() {
        val waits = mapOf("x" to listOf("fr"), "other" to listOf("de"))
        assertEquals(
            "x/fr" to "fr",
            languageToOffer(waits, seen = emptySet(), asked = emptySet(), extractions = setOf("x"), installed = setOf("en"), changing = emptySet()),
        )
    }

    @Test
    fun aLanguageIsOfferedOnce() {
        val waits = mapOf("x" to listOf("fr"))
        fun offer(seen: Set<String> = emptySet(), asked: Set<String> = emptySet(), installed: Set<String> = emptySet(), changing: Set<String> = emptySet()) =
            languageToOffer(waits, seen, asked, setOf("x"), installed, changing)
        assertNull(offer(seen = waitKeys(waits)))
        assertNull(offer(asked = setOf("x/fr")))
        assertNull(offer(installed = setOf("fr")))
        assertNull(offer(changing = setOf("fr")))
    }

    @Test
    fun anOfferClosesOnceItIsNoLongerNeeded() {
        fun stillNeeded(
            waits: Map<String, List<String>> = mapOf("x" to listOf("de")),
            extractions: Set<String> = setOf("x"),
            installed: Set<String> = setOf("en"),
            changing: Set<String> = emptySet(),
        ) = offerStillNeeded("x/de", waits, extractions, installed, changing)
        assertTrue(stillNeeded())
        assertFalse(stillNeeded(waits = emptyMap()))
        assertFalse(stillNeeded(waits = mapOf("x" to listOf("fr"))))
        assertFalse(stillNeeded(installed = setOf("de")))
        assertFalse(stillNeeded(changing = setOf("de")))
        assertFalse(stillNeeded(extractions = emptySet()))
    }

    @Test
    fun aSyncedTranslationSettlesTheOffer() {
        val waiting = summary()
        val synced = summary(translations = arrayOf(translation("t", "en", "Opening hours")))
        val stale = summary(translations = arrayOf(translation("t", "en", "Old", current = false)))
        assertEquals(setOf("x"), untranslatedExtractions(listOf(waiting), "en"))
        assertEquals(setOf("x"), untranslatedExtractions(listOf(stale), "en"))
        assertEquals(emptySet<String>(), untranslatedExtractions(listOf(synced), "en"))
        // Another Primary language still needs its own translation.
        assertEquals(setOf("x"), untranslatedExtractions(listOf(synced), "de"))

        val waits = mapOf("x" to listOf("fr"))
        val extractions = untranslatedExtractions(listOf(synced), "en")
        assertFalse(offerStillNeeded("x/fr", waits, extractions, installed = setOf("en"), changing = emptySet()))
        assertNull(languageToOffer(waits, emptySet(), emptySet(), extractions, installed = setOf("en"), changing = emptySet()))
    }
}
