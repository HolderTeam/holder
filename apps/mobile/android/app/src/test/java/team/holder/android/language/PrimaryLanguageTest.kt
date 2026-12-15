package team.holder.android.language

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Test

class PrimaryLanguageTest {
    @Test
    fun englishWhenThereIsNoSupportedLanguage() {
        assertEquals("en", primaryLanguageOrDefault(null))
    }

    @Test
    fun usesTheFirstSupportedSystemLanguage() {
        assertEquals("fr", primaryLanguageFromLocales(listOf("tlh", "fr-CA", "en-GB")))
        assertEquals("en", primaryLanguageFromLocales(listOf("en-GB", "fr-CA")))
        assertEquals(null, primaryLanguageFromLocales(listOf("tlh")))
    }

    @Test
    fun keepsAChosenLanguage() {
        assertEquals("fr", primaryLanguageOrDefault("fr"))
    }

    @Test
    fun aLanguageMlKitCannotTranslateIntoFallsBackToEnglish() {
        assertEquals("en", primaryLanguageOrDefault("tlh"))
        assertEquals("en", primaryLanguageOrDefault(""))
    }

    private class Fake(var stored: String = "en", val downloaded: Set<String> = setOf("en")) {
        val requested = mutableListOf<String>()
        suspend fun choose(language: String, installed: suspend () -> Set<String> = { downloaded }) =
            choosePrimaryLanguage(language, true, { stored = it }, { stored }, installed) { requested += it }
    }

    @Test
    fun choosingALanguageNotOnTheDeviceOffersIt() = runBlocking {
        val fake = Fake()
        fake.choose("fr")
        assertEquals("fr", fake.stored)
        assertEquals(listOf("fr"), fake.requested)
    }

    @Test
    fun aDownloadedLanguageIsNotOffered() = runBlocking {
        val fake = Fake(downloaded = setOf("en", "fr"))
        fake.choose("fr")
        assertEquals(emptyList<String>(), fake.requested)
    }

    @Test
    fun failingToReadTheDownloadedLanguagesKeepsTheChoiceAndOffersNothing() = runBlocking {
        val fake = Fake()
        fake.choose("fr") { error("model lookup failed") }
        assertEquals("fr", fake.stored)
        assertEquals(emptyList<String>(), fake.requested)
    }

    @Test
    fun aLanguageTheUserHasMovedOffIsNotOffered() = runBlocking {
        val fake = Fake()
        // The lookup for French finishes after the user has chosen English again.
        fake.choose("fr") {
            fake.stored = "en"
            fake.downloaded
        }
        assertEquals(emptyList<String>(), fake.requested)
    }
}
