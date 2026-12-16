package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Test

class RemoveAttachmentTextTest {
    @Test
    fun namesTheAttachmentAndSaysWhatStays() {
        assertEquals(
            "“Receipt.pdf” will no longer be attached to this card. It stays in the project, and any link to it in the card's text stays too.",
            removeAttachmentText("Receipt.pdf"),
        )
    }

    @Test
    fun unnamedAttachmentStillReads() {
        assertEquals(true, removeAttachmentText(null).startsWith("“This attachment” will no longer"))
        assertEquals(true, removeAttachmentText(" ").startsWith("“This attachment” will no longer"))
    }
}
