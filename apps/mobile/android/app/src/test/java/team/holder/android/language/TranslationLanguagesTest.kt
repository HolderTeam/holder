package team.holder.android.language

import org.junit.Assert.assertEquals
import org.junit.Test

class TranslationLanguagesTest {
    private val names = mapOf("fr" to "French", "de" to "German", "en" to "English", "sv" to "Swedish", "af" to "Afrikaans")

    @Test
    fun downloadedLanguagesComeFirstThenEachGroupByName() {
        val ordered = orderTranslationLanguages(listOf("sv", "fr", "af", "en", "de"), setOf("en", "sv")) {
            names.getValue(it)
        }
        assertEquals(listOf("en", "sv", "af", "fr", "de"), ordered)
    }

    @Test
    fun namesSortWithoutRegardToCase() {
        val ordered = orderTranslationLanguages(listOf("b", "a"), emptySet()) { if (it == "a") "ewe" else "Dutch" }
        assertEquals(listOf("b", "a"), ordered)
    }
}
