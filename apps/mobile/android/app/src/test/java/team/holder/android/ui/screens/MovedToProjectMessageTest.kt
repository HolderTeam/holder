package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.HolderProject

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

    @Test
    fun saysWhenACardWouldLeaveEncryption() {
        val encrypted = HolderProject("a", "Diary", null, "encrypted_git")
        val plain = HolderProject("b", "Website", null, "plain")
        assertTrue(leavesEncryption(encrypted, plain))
        assertFalse(leavesEncryption(encrypted, encrypted))
        assertFalse(leavesEncryption(plain, plain))
        assertFalse(leavesEncryption(plain, encrypted))
    }
}
