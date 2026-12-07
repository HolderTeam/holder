package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.ui.Output
import team.holder.android.ui.screens.contributorRole
import team.holder.android.ui.screens.removalWarning

class ContributorsTest {
    private val bob = Contributor.Member("bob", owner = false, id = 2)
    private val owner = Contributor.Member("Owner", owner = true, id = 1)
    private val bobsPhone = RepositoryKey(10, "Holder — notes — Bob's phone (bob, #2)")
    private val bobsTablet = RepositoryKey(11, "Holder — notes — Tablet (bob, #2)")
    private val carolsPhone = RepositoryKey(12, "Holder — notes — Carol's phone (carol, #3)")
    private val ownersLaptop = RepositoryKey(13, "Holder — notes — Laptop (Owner, #1)")
    private val byHand = RepositoryKey(14, "My laptop")

    @Test
    fun `the owner comes first, then everyone else by name, each with their account id`() {
        val json = """[{"login":"zoe","id":5},{"login":"Owner","id":1},{"login":"bob","id":2},{"id":3},{"login":"noid"}]"""
        assertEquals(
            listOf(owner, bob, Contributor.Member("zoe", owner = false, id = 5)),
            Contributors.parseCollaborators(json, "owner"),
        )
    }

    @Test
    fun `an invitation keeps its id, so it can be cancelled`() {
        val json = """[{"id":42,"invitee":{"login":"newbie"}},{"id":0,"invitee":{"login":"broken"}},{"id":7}]"""
        assertEquals(listOf(Contributor.Invited("newbie", 42)), Contributors.parseInvitations(json))
    }

    @Test
    fun `a key's title says whose device it is`() {
        assertEquals(2L, bobsPhone.userId)
        assertEquals("bob", bobsPhone.login)
        assertEquals("Bob's phone", bobsPhone.deviceName)
        assertNull(byHand.userId)
        assertNull(byHand.login)
        assertNull(byHand.deviceName)
        assertEquals(
            listOf(RepositoryKey(10, "Holder — notes — Bob's phone (bob, #2)")),
            Contributors.parseKeys("""[{"id":10,"title":"Holder — notes — Bob's phone (bob, #2)"},{"title":"no id"}]"""),
        )
    }

    @Test
    fun `removing someone takes only their own devices' keys`() {
        val keys = listOf(bobsPhone, carolsPhone, bobsTablet, ownersLaptop, byHand)
        assertEquals(listOf(bobsPhone, bobsTablet), Contributors.keysOf(keys, bob.id))
    }

    @Test
    fun `devices that can still sync are those of people who are no longer contributors`() {
        val keys = listOf(bobsPhone, carolsPhone, ownersLaptop, byHand)
        assertEquals(listOf(carolsPhone), Contributors.leftoverKeys(keys, listOf(owner, bob, Contributor.Invited("carol", 9))))
    }

    @Test
    fun `the list read again says whether a removal or cancellation happened`() {
        val invitation = Contributor.Invited("carol", 9)
        assertTrue(Contributors.stillThere(bob, listOf(owner, bob.copy(login = "bob-renamed"))))
        assertFalse(Contributors.stillThere(bob, listOf(owner)))
        assertTrue(Contributors.stillThere(invitation, listOf(owner, invitation)))
        assertFalse(Contributors.stillThere(invitation, listOf(owner)))
        assertTrue(Contributors.acceptedFirst(invitation, listOf(owner, Contributor.Member("Carol", owner = false, id = 3))))
        assertFalse(Contributors.acceptedFirst(invitation, listOf(owner)))
    }

    @Test
    fun `the owner is told what a removal came to`() {
        val invitation = Contributor.Invited("carol", 9)
        val error = GitHubError.Unexpected(500, "boom")
        fun said(contributor: Contributor, outcome: RemovalOutcome) = removalMessage(contributor, outcome) { "GitHub said no" }

        assertEquals(Output.done("Removed bob."), said(bob, RemovalOutcome.Removed(0, 0)))
        assertEquals(Output.done("Removed bob and their 2 devices."), said(bob, RemovalOutcome.Removed(2, 0)))
        assertEquals(
            Output.needsYou("Removed bob, but 1 device of theirs can still sync. Remove it below."),
            said(bob, RemovalOutcome.Removed(1, 1)),
        )
        assertEquals(
            Output.needsYou("Removed bob, but couldn't check whether their devices can still sync. Open this page again to check.", "GitHub said no"),
            said(bob, RemovalOutcome.Removed(0, 0, error)),
        )
        assertEquals(Output.needsYou("Couldn't remove bob: GitHub said no"), said(bob, RemovalOutcome.NotRemoved(error)))
        assertEquals(
            Output.needsYou("Couldn't check with GitHub that bob was removed. Check the list again.", "GitHub said no"),
            said(bob, RemovalOutcome.Unconfirmed(error)),
        )
        assertEquals(Output.needsYou("bob is still a contributor. Try again."), said(bob, RemovalOutcome.StillThere))
        assertEquals(Output.done("Cancelled carol's invitation."), said(invitation, RemovalOutcome.Cancelled))
        assertEquals(Output.needsYou("carol's invitation is still open. Try again."), said(invitation, RemovalOutcome.StillThere))
        assertEquals(
            Output.needsYou("carol had already accepted, so they're now a contributor. Remove them if you meant to."),
            said(invitation, RemovalOutcome.AcceptedFirst),
        )
    }

    @Test
    fun `rows and warnings say what each person is and what removing them does`() {
        assertEquals("Owner", contributorRole(owner))
        assertEquals("Invited, hasn't accepted yet", contributorRole(Contributor.Invited("bob", 1)))
        assertEquals(
            "bob will no longer be able to sync this project. Any data already downloaded will remain on bob's devices.",
            removalWarning(bob),
        )
    }
}
