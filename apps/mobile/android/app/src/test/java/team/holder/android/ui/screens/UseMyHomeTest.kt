package team.holder.android.ui.screens

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.HolderProject
import team.holder.android.contract.ConflictException
import team.holder.android.contract.InvalidArgumentException

class UseMyHomeTest {
    private val home = HolderProject("p1", "Home", null, "encrypted_git", isHome = true)

    @Test
    fun `it is offered only while nothing was made here`() {
        assertTrue(offersMyHome(listOf(home), 1))
        assertTrue(offersMyHome(listOf(home), 0))
        assertFalse("not before the cards are counted", offersMyHome(listOf(home), null))
        assertFalse(offersMyHome(listOf(home), 2))
        assertFalse(offersMyHome(listOf(home.copy(gitRemoteUrl = "git@example.com:a/b.git")), 1))
        assertFalse(offersMyHome(listOf(home.copy(isHome = false)), 1))
        assertFalse(offersMyHome(listOf(home, home.copy(projectId = "p2", isHome = false)), 1))
        assertFalse(offersMyHome(emptyList(), 0))
    }

    @Test
    fun `it says why a Home wasn't taken on`() {
        val refused = homeNotUsedText(ConflictException("conflict: notes.txt is in the way"))
        assertTrue("nothing was changed" in refused)
        assertTrue(refused.endsWith("The reason: notes.txt is in the way."))
        assertTrue("set up syncing for Home" in homeNotUsedText(HomeDoesNotSyncException()))
        assertTrue("ordinary project" in homeNotUsedText(InvalidArgumentException("not a Home")))
        assertTrue("the keyring is locked" in homeNotUsedText(IllegalStateException("the keyring is locked")))
    }
}
