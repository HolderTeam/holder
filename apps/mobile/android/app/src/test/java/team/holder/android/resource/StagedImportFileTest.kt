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
}
