package team.holder.android.resource

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.HolderResource

class AttachMenuTest {
    private fun resource(id: String, type: String) = HolderResource(id, "p", type, id, 0L, 0L, emptyList())

    @Test
    fun fromThisProjectLeavesOutDerivedTextAndWhatsAttached() {
        val all = listOf(
            resource("photo", "image"),
            resource("scan", "document"),
            resource("zip", "thing"),
            resource("text", "extraction"),
            resource("french", "holder.translation"),
        )
        assertEquals(listOf("photo", "zip"), attachableFromProject(all, setOf("scan")).map { it.resourceId })
    }

    @Test
    fun displayNameDropsALeadingId() {
        assertEquals("bibliotheque.pdf", attachmentDisplayName("37dccde3-93c4-4007-a265-b2235bc30e57-bibliotheque.pdf"))
        assertEquals("Receipt.pdf", attachmentDisplayName("Receipt.pdf"))
        assertEquals("Attachment", attachmentDisplayName(null))
        assertEquals("Attachment", attachmentDisplayName("  "))
    }
}
