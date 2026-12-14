package team.holder.android.resource

import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class StagedImportFileTest {
    private val staging = Files.createTempDirectory("staging").toFile()

    @Test
    fun keepsTheRealNameSoTheResourceIsNamedAfterIt() {
        val file = stagedImportFile(staging, "bibliotheque.pdf")
        assertEquals("bibliotheque.pdf", file.name)
        assertTrue(file.parentFile!!.isDirectory)
    }

    @Test
    fun twoFilesWithTheSameNameGetSeparateFolders() {
        assertNotEquals(
            stagedImportFile(staging, "scan.pdf").parentFile,
            stagedImportFile(staging, "scan.pdf").parentFile,
        )
    }

    @Test
    fun aNameCannotEscapeItsFolder() {
        val file = stagedImportFile(staging, "../../notes.txt")
        assertEquals("notes.txt", file.name)
        assertEquals(staging, file.parentFile!!.parentFile)
    }

    @Test
    fun aBlankNameFallsBackToFile() {
        assertEquals("file", stagedImportFile(staging, "").name)
    }

    @Test
    fun aNameThatIsOnlyAnExtensionKeepsItsType() {
        // Core reads ".pdf" as a name with no extension, which would skip PDF indexing.
        assertEquals("file.pdf", stagedImportFile(staging, ".pdf", "pdf").name)
        assertEquals("file.PDF", stagedImportFile(staging, ".PDF", "pdf").name)
    }

    @Test
    fun aNameWithoutAnExtensionTakesThePickersType() {
        assertEquals("Scan 2026.pdf", stagedImportFile(staging, "Scan 2026", "pdf").name)
        assertEquals(".notes.pdf", stagedImportFile(staging, ".notes", "pdf").name)
        assertEquals("report..pdf", stagedImportFile(staging, "report.", "pdf").name)
    }

    @Test
    fun anExistingExtensionIsKept() {
        assertEquals("notes.txt", stagedImportFile(staging, "notes.txt", "pdf").name)
        assertEquals("Scan 2026", stagedImportFile(staging, "Scan 2026", null).name)
    }
}
