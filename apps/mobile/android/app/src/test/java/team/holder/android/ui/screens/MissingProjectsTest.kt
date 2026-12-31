package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.MissingProject
import team.holder.android.contract.MissingProjectReason

class MissingProjectsTest {
    private fun missing(reason: MissingProjectReason, canBeOpened: Boolean = false, error: String? = null) =
        MissingProject("p", "Garden", reason, canBeOpened, error)

    @Test
    fun `a project waiting for its cards is left to its own row`() {
        val removed = missing(MissingProjectReason.REMOVED_HERE, canBeOpened = true)
        assertEquals(listOf(removed), notInTheList(listOf(missing(MissingProjectReason.NOT_FETCHED), removed)))
    }

    @Test
    fun `the project list doesn't mention projects deleted here`() {
        val removed = missing(MissingProjectReason.REMOVED_HERE, canBeOpened = true)
        val elsewhere = missing(MissingProjectReason.NEVER_SYNCED)
        assertEquals(null, missingProjectsLabel(listOf(removed, missing(MissingProjectReason.NOT_FETCHED))))
        assertEquals("1 project isn't on this device", missingProjectsLabel(listOf(removed, elsewhere)))
        assertEquals("2 projects aren't on this device", missingProjectsLabel(listOf(elsewhere, missing(MissingProjectReason.CANNOT_OPEN))))
    }

    @Test
    fun `each reason says what can be done`() {
        assertEquals("It was deleted from this device.", whyMissing(missing(MissingProjectReason.REMOVED_HERE, canBeOpened = true)))
        assertTrue("nothing to bring back" in whyMissing(missing(MissingProjectReason.REMOVED_HERE)))
        assertTrue("newer version" in whyMissing(missing(MissingProjectReason.REMOVED_HERE, error = "damaged")))
        assertTrue("Set up sync there" in whyMissing(missing(MissingProjectReason.NEVER_SYNCED)))
        assertTrue("newer version" in whyMissing(missing(MissingProjectReason.CANNOT_OPEN, error = "damaged")))
        assertEquals("Holder couldn't open it here yet.", whyMissing(missing(MissingProjectReason.CANNOT_OPEN, canBeOpened = true)))
    }

    @Test
    fun `only a project that isn't here and can be read is offered for removal`() {
        assertTrue(canBeRemoved(missing(MissingProjectReason.REMOVED_HERE)))
        assertTrue(canBeRemoved(missing(MissingProjectReason.NEVER_SYNCED)))
        assertFalse(canBeRemoved(missing(MissingProjectReason.NOT_FETCHED)))
        assertFalse(canBeRemoved(MissingProject("p", null, MissingProjectReason.CANNOT_OPEN, false, "damaged")))
        assertEquals("You removed it from your list.", whyRemoved(missing(MissingProjectReason.CANNOT_OPEN, canBeOpened = true)))
        assertTrue("Set up sync there" in whyRemoved(missing(MissingProjectReason.NEVER_SYNCED)))
    }
}
