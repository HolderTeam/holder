package team.holder.android.language

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

// The same cases as the daemon's tests/TranslationPreview_test.cpp, so both stay in step.
class TranslationTextTest {
    private val line = "Cette collection contient plusieurs centaines de documents"

    @Test
    fun joinsProseWrapsAndKeepsParagraphBreaks() {
        assertEquals(
            "$line anciens.\r\n\r\nNouvelle section",
            reflowProse("$line\r\nanciens.\r\n\r\nNouvelle section", "fr"),
        )
        assertEquals("$line égarés.", reflowProse("$line\négarés.", "fr"))
        assertEquals("$line historiques.", reflowProse("$line histo­\nriques.", "fr"))
    }

    @Test
    fun keepsStructuralBreaks() {
        for (boundary in listOf("\n\n", "\n  ", "\n\t", "\n- ", "\n1. ", "\n* ", "\na) ", "\n• ", ".\n", ":\n", "-\n", "\r\n\r\n")) {
            assertNull(boundary, reflowProse(line + boundary + "anciens.", "fr"))
        }
        assertNull(reflowProse("Et dans les bois\nla nuit tombe", "fr"))
        assertNull(reflowProse("- $line\nanciens.", "fr"))
        assertNull(reflowProse("$line\nNouvelle section", "fr"))
    }

    @Test
    fun joinsGermanContinuationsThatStartWithANoun() {
        val page = "Die Stadtbibliothek öffnet am Montag, den 7. September, wieder. Der Haupteingang an der\n" +
            "Marktstraße bleibt bis Ende Oktober geschlossen. Bitte benutzen Sie während dieser Zeit den\n" +
            "barrierefreien Eingang am Innenhof."
        val joined = reflowProse(page, "de")
        assertEquals(
            "Die Stadtbibliothek öffnet am Montag, den 7. September, wieder. Der Haupteingang an der " +
                "Marktstraße bleibt bis Ende Oktober geschlossen. Bitte benutzen Sie während dieser Zeit den " +
                "barrierefreien Eingang am Innenhof.",
            joined,
        )
        // Other languages keep a break before a capital.
        assertTrue("der\nMarktstraße" in reflowProse(page, "fr")!!)
    }
}
