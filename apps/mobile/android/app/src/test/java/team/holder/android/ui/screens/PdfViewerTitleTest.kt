package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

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
    fun textWithNoLinesHasNoTitle() {
        assertNull(firstLine(listOf("", "  \n\t")))
        assertNull(firstLine(emptyList()))
    }
}
