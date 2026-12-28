package team.holder.android

import org.junit.Assert.assertEquals
import org.junit.Test

class HolderCardLinksTest {
    @Test
    fun cardNavigationOnlyOffersCardTargets() {
        val outgoing = listOf("identity", "card", "ai_thread", "ai_message", "resource").map { type ->
            HolderOutgoingLink("same-id", type, "mentions", null, null)
        }
        val links = HolderCardLinks(outgoing, emptyList(), null, emptyList())
        assertEquals(listOf(outgoing[1]), links.outgoingCards)
        assertEquals(outgoing, links.outgoing)
    }
}
