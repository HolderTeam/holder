package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.contract.ExtractionPage

/** Matches first_line in core's Attachments.cpp, which titles the Resources row. */
class PdfViewerTitleTest {
    @Test
    fun theFirstLineWithTextIsTheTitle() {
        assertEquals("Horaires", firstLine(listOf("", " \t\r\n  Horaires  \nLundi", "Mardi")))
    }

    @Test
    fun aTitleCanComeFromALaterPage() {
        assertEquals("Page two", firstLine(listOf("\u000C\u000B", "\r\nPage two")))
    }

    @Test
    fun theHeaderFallsBackToTheSavedTextBeforeTheFileName() {
        val pages = listOf(ExtractionPage(1, "\nHoraires"))
        assertEquals("Opening hours", pdfViewerTitle("Opening hours", pages, "uuid.pdf"))
        // Resources couldn't list the attachment's summary.
        assertEquals("Horaires", pdfViewerTitle(null, pages, "uuid.pdf"))
        assertEquals("uuid.pdf", pdfViewerTitle(null, listOf(ExtractionPage(1, " ")), "uuid.pdf"))
        assertEquals("uuid.pdf", pdfViewerTitle(null, null, "uuid.pdf"))
    }

    @Test
    fun textWithNoLinesHasNoTitle() {
        assertNull(firstLine(listOf("", "  \n\t")))
        assertNull(firstLine(emptyList()))
    }
}
