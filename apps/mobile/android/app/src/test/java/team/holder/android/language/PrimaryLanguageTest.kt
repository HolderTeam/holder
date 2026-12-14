package team.holder.android.language

import org.junit.Assert.assertEquals
import org.junit.Test

class PrimaryLanguageTest {
    @Test
    fun englishUntilTheUserChoosesAnother() {
        assertEquals("en", primaryLanguageOrDefault(null))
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
}
