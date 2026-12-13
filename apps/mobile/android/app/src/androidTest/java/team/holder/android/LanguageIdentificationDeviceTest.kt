package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.language.LanguageEstimate
import team.holder.android.language.cardProse
import team.holder.android.language.identifyLanguage

// Runs the bundled model, so it needs neither a network nor a model download.
@RunWith(AndroidJUnit4::class)
class LanguageIdentificationDeviceTest {
    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private var previous: Boolean? = null

    @Before
    fun allowMlKit() = runBlocking {
        previous = OnDeviceMlKit.allowed(context).first()
        OnDeviceMlKit.setAllowed(context, true)
    }

    @After
    fun restoreSetting() = runBlocking { OnDeviceMlKit.setAllowed(context, previous) }

    private fun identify(text: String) = runBlocking { identifyLanguage(context, text) }

    private fun assertLanguage(expected: String, text: String) {
        val estimate = identify(text)
        if (estimate !is LanguageEstimate.Confident) fail("Expected $expected for \"$text\", got $estimate")
        assertEquals(text, expected, (estimate as LanguageEstimate.Confident).language.languageTag)
    }

    @Test
    fun identifiesLatinAndNonLatinScripts() {
        assertLanguage("fr", "Le chat dort sur le canapé depuis ce matin.")
        assertLanguage("de", "Die Besprechung wurde auf nächsten Donnerstag verschoben.")
        assertLanguage("fi", "Kokous siirrettiin ensi torstaille iltapäivällä.")
        assertLanguage("ru", "Встреча перенесена на следующий четверг.")
        assertLanguage("el", "Η συνάντηση μεταφέρθηκε την επόμενη Πέμπτη.")
        assertLanguage("ar", "تم تأجيل الاجتماع إلى يوم الخميس القادم.")
        assertLanguage("hi", "बैठक अगले गुरुवार तक के लिए स्थगित कर दी गई है।")
        assertLanguage("ja", "会議は来週の木曜日に延期されました。")
    }

    @Test
    fun shortPhrasesAreAttempted() {
        // A short title is legitimate input: it gets an answer or an honest Uncertain, never an error.
        for (text in listOf("Bonjour tout le monde", "Wie geht's?", "OK", "x", "12345", "🙂")) {
            val estimate = identify(text)
            assertTrue("$text gave $estimate", estimate is LanguageEstimate.Confident || estimate is LanguageEstimate.Uncertain)
        }
    }

    // Android's regex engine is ICU, not the JVM's, so the address pattern is checked here too.
    @Test
    fun addressesEndAtNonBreakingSpacesOnAndroid() {
        assertEquals("Voir \u00A0Puis continuer.", cardProse("Voir https://exemple.fr\u00A0Puis continuer."))
        assertEquals("Voir \u202F: la suite", cardProse("Voir www.exemple.fr\u202F: la suite"))
    }

    @Test
    fun blankTextIsNoText() {
        assertEquals(LanguageEstimate.NoText, identify(""))
        assertEquals(LanguageEstimate.NoText, identify("  \n "))
    }

    @Test
    fun strictPrivacyRefusesBeforeMlKitRuns() = runBlocking {
        OnDeviceMlKit.setAllowed(context, false)
        try {
            identifyLanguage(context, "Le chat dort.")
            fail("Strict Privacy Mode should refuse")
        } catch (_: IllegalStateException) {
        }
    }
}
