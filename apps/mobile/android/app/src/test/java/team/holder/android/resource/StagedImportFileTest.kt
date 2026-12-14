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
    fun aLongNameStillFitsAfterGainingAnExtension() {
        val name = "a".repeat(252)
        val file = stagedImportFile(staging, name, "pdf")
        assertEquals("a".repeat(251) + ".pdf", file.name)
        assertEquals(255, file.name.toByteArray().size)
        // The file system accepts it.
        assertTrue(file.createNewFile())
    }

    @Test
    fun aLongNameIsCutBetweenWholeCharacters() {
        // "é" is two bytes and "😀" four; neither may be split.
        val accented = fitFileName("é".repeat(130) + ".pdf")
        assertEquals("é".repeat(125) + ".pdf", accented)
        val emoji = fitFileName("😀".repeat(70) + ".pdf")
        assertEquals("😀".repeat(62) + ".pdf", emoji)
        assertTrue(emoji.toByteArray().size <= 255)
        assertTrue(stagedImportFile(staging, "😀".repeat(70), "pdf").createNewFile())
    }

    @Test
    fun aLongNameWithoutAnExtensionIsShortenedFromTheEnd() {
        // No dot, and no type from the picker.
        val plain = stagedImportFile(staging, "c".repeat(300), null)
        assertEquals("c".repeat(255), plain.name)
        assertTrue(plain.createNewFile())
        // A leading dot is part of the name, not an extension.
        assertEquals("." + "d".repeat(254), fitFileName("." + "d".repeat(300)))
        // An overlong text after the last dot isn't an extension either.
        assertEquals("e." + "f".repeat(253), fitFileName("e." + "f".repeat(300)))
    }

    @Test
    fun aNameThatFitsIsUnchanged() {
        val name = "b".repeat(251) + ".pdf"
        assertEquals(name, fitFileName(name))
    }

    @Test
    fun anExistingExtensionIsKept() {
        assertEquals("notes.txt", stagedImportFile(staging, "notes.txt", "pdf").name)
        assertEquals("Scan 2026", stagedImportFile(staging, "Scan 2026", null).name)
    }
}
