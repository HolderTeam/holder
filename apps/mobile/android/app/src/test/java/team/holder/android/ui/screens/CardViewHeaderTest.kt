package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Test

class CardViewHeaderTest {
    @Test
    fun locationIsTheProjectAndTheCardsAbove() {
        assertEquals("Home", cardLocation("Home", listOf("Pancakes")))
        assertEquals("Home › Recipes › Breakfast", cardLocation("Home", listOf("Recipes", "Breakfast", "Pancakes")))
        // Path unknown: just the project.
        assertEquals("Home", cardLocation("Home", emptyList()))
    }

    @Test
    fun relativeWordsAreLowercaseAfterEdited() {
        assertEquals("yesterday", sentenceTail("Yesterday"))
        assertEquals("just now", sentenceTail("Just now"))
        assertEquals("3 days ago", sentenceTail("3 days ago"))
        assertEquals("Dec 12", sentenceTail("Dec 12"))
    }
}
