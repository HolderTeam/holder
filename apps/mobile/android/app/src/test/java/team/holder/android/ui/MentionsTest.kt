package team.holder.android.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class MentionsTest {
    @Test
    fun anExcerptFindsTheMatchByUtf8Bytes() {
        val text = "Café notes: the quartz garden."
        val start = text.encodeToByteArray().size - "quartz garden.".length
        val excerpt = mentionExcerpt(text, start, start + "quartz garden".length)
        assertEquals(MentionExcerpt("Café notes: the ", "quartz garden", "."), excerpt)
    }

    @Test
    fun anExcerptIsCutAtSpacesAndKeptOnOneLine() {
        val text = "one two three four five\nsix seven EIGHT nine ten eleven twelve"
        val start = text.indexOf("EIGHT")
        val excerpt = mentionExcerpt(text, start, start + 5, context = 12)!!
        assertEquals("six seven ", excerpt.before)
        assertEquals("EIGHT", excerpt.match)
        assertEquals(" nine ten…", excerpt.after)
    }

    @Test
    fun anExcerptStaysOnTheMentionsLine() {
        val text = "# Saturday walk\n\nWe started at Elizabeth Quay.\nThen the river."
        val start = text.indexOf("Elizabeth Quay")
        assertEquals(MentionExcerpt("We started at ", "Elizabeth Quay", "."), mentionExcerpt(text, start, start + 14))
    }

    @Test
    fun anExcerptOutsideTheTextIsNone() {
        assertNull(mentionExcerpt("short", 2, 40))
        assertNull(mentionExcerpt("short", 3, 3))
    }

    @Test
    fun aPlaceNamesTheParentsOrTheTopLevel() {
        assertEquals("Top level", mentionPlace(listOf("c" to "Garden")))
        assertEquals("Notes › Places", mentionPlace(listOf("a" to "Notes", "b" to "Places", "c" to "Garden")))
        assertNull(mentionPlace(null))
    }

    @Test
    fun anOpeningSkipsTheTitleHeadingAndIsCutBetweenWords() {
        assertEquals("The rose garden behind the library.", mentionOpening("# Quartz Garden\n\nThe rose garden behind the library.", "Quartz Garden"))
        assertEquals("#compost #ferries", mentionOpening("\n#compost #ferries", "Tagged"))
        assertEquals("one two…", mentionOpening("one two three", "Title", limit = 10))
        assertNull(mentionOpening("## quartz garden\n\n", "Quartz Garden"))
    }

    @Test
    fun duplicatesAreCardsAnotherMatchesExactly() {
        val cards = mapOf(
            "a" to listOf("Garden", "p", "Roses"),
            "b" to listOf("Garden", "p", "Roses"),
            "c" to listOf("Garden", "p", "Roses and more"),
            "d" to listOf("Garden", null, "Roses"),
        )
        assertEquals(setOf("a", "b"), duplicateCards(cards))
        assertEquals(emptySet<String>(), duplicateCards(mapOf("a" to listOf("Garden"))))
    }

    @Test
    fun suggestedTagsLeaveOutTheCardsAndThoseShown() {
        val shown = suggestedTagsToShow(
            suggested = listOf("compost", "garden/roses", "poetry", "worms"),
            cardTags = listOf("poetry"),
            shown = listOf("worms"),
            input = "",
        )
        assertEquals(listOf("compost", "garden/roses"), shown)
        assertEquals(listOf("garden/roses"), suggestedTagsToShow(listOf("compost", "garden/roses"), emptyList(), emptyList(), "Gar"))
    }

    @Test
    fun suggestedTagLabel_saysHowManySimilarCardsHaveIt() {
        assertEquals("compost", suggestedTagLabel("compost", 0))
        assertEquals("compost · 4 similar cards", suggestedTagLabel("compost", 4))
    }
}
