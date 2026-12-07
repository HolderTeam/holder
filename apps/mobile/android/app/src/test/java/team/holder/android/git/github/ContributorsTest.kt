package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.ui.screens.contributorRole
import team.holder.android.ui.screens.removalWarning

class ContributorsTest {
    @Test
    fun `the owner comes first, then everyone else by name`() {
        val json = """[{"login":"zoe"},{"login":"Owner"},{"login":"bob"},{"id":3}]"""
        assertEquals(
            listOf(
                Contributor.Member("Owner", owner = true),
                Contributor.Member("bob", owner = false),
                Contributor.Member("zoe", owner = false),
            ),
            Contributors.parseCollaborators(json, "owner"),
        )
    }

    @Test
    fun `an invitation keeps its id, so it can be cancelled`() {
        val json = """[{"id":42,"invitee":{"login":"newbie"}},{"id":0,"invitee":{"login":"broken"}},{"id":7}]"""
        assertEquals(listOf(Contributor.Invited("newbie", 42)), Contributors.parseInvitations(json))
    }

    @Test
    fun `rows and warnings say what each person is and what removing them does`() {
        assertEquals("Owner", contributorRole(Contributor.Member("me", owner = true)))
        assertEquals("Invited, hasn't accepted yet", contributorRole(Contributor.Invited("bob", 1)))
        assertEquals(
            "bob won't be able to sync Notes any more, and Holder removes their devices' access. Anything already on their devices stays there.",
            removalWarning(Contributor.Member("bob", owner = false), "Notes"),
        )
    }
}
