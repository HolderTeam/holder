package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class PdfViewSelectionTest {
    @Test
    fun theViewerFollowsTheDefaultUntilTheUserPicks() {
        // Opened before the summary arrived, then the Primary-language translation turns up.
        assertNull(selectedPdfView(null, null))
        assertEquals("english", selectedPdfView(null, "english"))
    }

    @Test
    fun aPickedViewWinsOverTheDefault() {
        assertEquals("text", selectedPdfView(PickedView("text"), "english"))
        assertNull(selectedPdfView(PickedView(null), "english"))
    }
}
