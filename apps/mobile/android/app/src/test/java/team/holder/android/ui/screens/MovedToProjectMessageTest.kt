package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Test

class MovedToProjectMessageTest {
    @Test
    fun saysHowManyLinksToPeopleStayedBehind() {
        assertEquals("Moved “Plan” to Shopping.", movedToProjectMessage("Plan", "Shopping", 0))
        assertEquals(
            "Moved “Plan” to Shopping. A link to 1 person stayed behind.",
            movedToProjectMessage("Plan", "Shopping", 1),
        )
        assertEquals(
            "Moved “Plan” to Shopping. Links to 2 people stayed behind.",
            movedToProjectMessage("Plan", "Shopping", 2),
        )
    }
}
