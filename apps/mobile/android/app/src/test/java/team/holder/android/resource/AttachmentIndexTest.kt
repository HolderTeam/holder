package team.holder.android.resource

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.contract.DeferredPdfOcr
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.ExtractionSource
import team.holder.android.contract.OcrPage

class AttachmentIndexTest {
    private val source = ExtractionSource("resource", "asset", "a".repeat(64))

    @Test
    fun mixedPdfRecognizesOnlyPagesWithoutEmbeddedText() = runBlocking {
        val rendered = mutableListOf<Int>()
        val result = checkNotNull(extractPages(source, 3, true, { if (it == 2) "Printed" else "" }) {
            rendered.add(it)
            if (it == 1) "Scanned" else ""
        })
        assertEquals(listOf(1, 3), rendered)
        assertEquals(listOf(ExtractionPage(1, "Scanned"), ExtractionPage(2, "Printed"), ExtractionPage(3, "")), result.pages)
        assertEquals(listOf(OcrPage(1)), result.ocr?.pages)
    }

    @Test
    fun strictPrivacyKeepsEmbeddedPagesInPlaceWithoutRunningRecognition() = runBlocking {
        val result = checkNotNull(extractPages(source, 2, false, { if (it == 1) "" else "Printed" }) {
            error("Recognition is disabled")
        })
        assertEquals(listOf(ExtractionPage(1, ""), ExtractionPage(2, "Printed")), result.pages)
        assertNull(result.ocr)
        assertEquals(true, result.deferBlankPdfPages)
    }

    @Test
    fun completionRecognizesOnlyDeferredPagesAndRecordsAnEmptyResult() = runBlocking {
        val rendered = mutableListOf<Int>()
        val pending = DeferredPdfOcr("revision", listOf(OcrPage(2)))
        val result = checkNotNull(extractPages(source, 3, true, { error("Embedded text is already saved") }, pending) {
            rendered.add(it)
            ""
        })
        assertEquals(listOf(2), rendered)
        assertEquals("revision", result.baseRevision)
        assertEquals(false, result.deferBlankPdfPages)
        assertNull(result.ocr)
    }

    @Test
    fun noTextDoesNotBlockALaterExtraction() = runBlocking {
        assertNull(extractPages(source, 1, false, null) { error("Recognition is disabled") })
        assertNull(extractPages(source, 1, true, null) { " " })
        assertNull(extractPages(source, 2, false, { "" }) { error("Recognition is disabled") })
    }
}
