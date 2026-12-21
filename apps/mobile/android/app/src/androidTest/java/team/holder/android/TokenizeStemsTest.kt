package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.Text
import team.holder.android.contract.TokenizeRequest
import team.holder.android.contract.TokenizeRequestScheme

/** Snowball's stemmers and stopword lists, built into core, reached from Kotlin. */
@RunWith(AndroidJUnit4::class)
class TokenizeStemsTest {
    @Test
    fun stemsCaseFoldedWordsInTheGivenLanguage() {
        val english = Text.tokenize(TokenizeRequest("Running RUNS ran", "en", TokenizeRequestScheme.STEMS))
        assertEquals("en", english.language)
        assertEquals("en", english.stemmer)
        assertEquals(listOf("run", "run", "ran"), english.tokens.map { it.normalized })

        val french = Text.tokenize(TokenizeRequest("Généralement", "fr", TokenizeRequestScheme.STEMS))
        assertEquals(listOf("général"), french.tokens.map { it.normalized })

        val unknown = Text.tokenize(TokenizeRequest("Straße", null, TokenizeRequestScheme.STEMS))
        assertEquals(null, unknown.language)
        assertEquals(listOf("strasse"), unknown.tokens.map { it.normalized })
    }

    @Test
    fun marksStopwordsInTheGivenLanguage() {
        val english = Text.tokenize(TokenizeRequest("The cats were here", "en-GB", TokenizeRequestScheme.STEMS))
        assertEquals(listOf(true, false, true, true), english.tokens.map { it.stopword })

        val none = Text.tokenize(TokenizeRequest("The cats", null, TokenizeRequestScheme.SEGMENTS))
        assertEquals(listOf(false, false), none.tokens.map { it.stopword })
        assertEquals(null, none.stopwords)

        // Norwegian stopwords, but no stemmer for nb.
        val bokmal = Text.tokenize(TokenizeRequest("ikke", "nb", TokenizeRequestScheme.STEMS))
        assertEquals("nb", bokmal.language)
        assertEquals(null, bokmal.stemmer)
        assertEquals("no", bokmal.stopwords)
        assertEquals(listOf(true), bokmal.tokens.map { it.stopword })
    }
}
