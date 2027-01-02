package team.holder.android.git.backup

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import team.holder.android.HolderProject
import team.holder.android.contract.RecoverySnapshotCard
import team.holder.android.contract.RecoverySnapshotCardPrivacyMode
import team.holder.android.contract.RecoverySnapshotPage
import java.io.File
import java.util.zip.GZIPInputStream

/**
 * Covers writeLines, the pure streaming/budget core -- writeDeviceSnapshot/deviceCards need a
 * real HolderNative/native library and aren't unit-testable without more infra, matching this
 * codebase's existing split between pure-logic and device-only coverage (see
 * GitHubBackfillTest's doc comment).
 */
class SnapshotWriterTest {
    @get:Rule
    val tempFolder = TemporaryFolder()

    private fun readGzipLines(file: File): List<String> =
        GZIPInputStream(file.inputStream()).bufferedReader(Charsets.UTF_8).readLines()

    @Test
    fun keepsRecordsWithoutCardPreviewsAcrossPages() {
        val project = HolderProject("p", "Letters", null, "plain")
        val people = SnapshotWriter.projectLines(project) {
            RecoverySnapshotPage(emptyList(), listOf("person", "claim"))
        }
        val destination = tempFolder.newFile()
        val result = SnapshotWriter.writeEntries(people, destination, 10_000)
        assertEquals(0, result.cardCount)
        val group = SnapshotReader.readGroups(destination).single()
        assertEquals(0, group.cardCount)
        assertEquals("person\nclaim", group.snapshot)

        val letter = RecoverySnapshotCard(
            cardId = "c",
            projectId = project.projectId,
            projectName = project.name,
            privacyMode = RecoverySnapshotCardPrivacyMode.PLAIN,
            title = "Letter",
            content = "",
            tags = emptyList(),
            sortKey = 1.0,
            createdAt = 1,
            updatedAt = 1,
            links = emptyList(),
            milestones = emptyList(),
            resources = emptyList(),
            locations = emptyList(),
            writtenByAi = false,
        )
        val pages = SnapshotWriter.projectLines(project) { cursor ->
            if (cursor == null) RecoverySnapshotPage(emptyList(), listOf("person"), "more")
            else RecoverySnapshotPage(listOf(letter), listOf("claim", "letter"))
        }
        assertEquals(1, SnapshotWriter.writeEntries(pages, destination, 10_000).cardCount)
        val restored = SnapshotReader.readGroups(destination).single()
        assertEquals(1, restored.cardCount)
        assertEquals("person\nclaim\nletter", restored.snapshot)
    }

    @Test
    fun theBackupSaysWhichCommitsItBelongsTo() {
        val project = HolderProject("p", "Letters", null, "plain")
        // Saved and synced in between.
        val entries = SnapshotWriter.projectLines(project) { cursor ->
            if (cursor == null) RecoverySnapshotPage(emptyList(), listOf("a", "b"), "more", commit = "c1", syncedCommit = "s1")
            else RecoverySnapshotPage(emptyList(), listOf("c"), commit = "c2", syncedCommit = "c2")
        }.toList()
        val destination = tempFolder.newFile()
        SnapshotWriter.writeEntries(entries.asSequence(), destination, 10_000)
        val whole = SnapshotReader.readGroups(destination).single()
        assertEquals("c2" to "s1", whole.commit to whole.syncedCommit)

        SnapshotWriter.writeEntries(entries.take(2).asSequence(), destination, 10_000)
        val cutShort = SnapshotReader.readGroups(destination).single()
        assertEquals("c1" to "s1", cutShort.commit to cutShort.syncedCommit)

        SnapshotWriter.writeLines(sequenceOf(snapshotLine("q", "Local", "plain", "card")), destination, 10_000)
        val local = SnapshotReader.readGroups(destination).single()
        assertEquals(null to null, local.commit to local.syncedCommit)
    }

    @Test
    fun theBackupSaysWhichProjectWasHome() {
        val page = RecoverySnapshotPage(emptyList(), listOf("card"))
        val entries = listOf(
            HolderProject("h", "Home", null, "encrypted_git", isHome = true),
            HolderProject("p", "Home", null, "plain"),
        ).asSequence().flatMap { project -> SnapshotWriter.projectLines(project) { page } }
        val destination = tempFolder.newFile()
        SnapshotWriter.writeEntries(entries, destination, 10_000)
        assertEquals(listOf(true, false), SnapshotReader.readGroups(destination).map { it.isHome })
    }

    @Test
    fun aLargeProjectWithPeopleKeepsEarlierProjectsAndTheRecordsThatFit() {
        val project = HolderProject("p", "Letters", null, "plain")
        val previous = SnapshotEntry(snapshotLine("q", "Journal", "plain", "new card"), isCard = true)
        val claims = List(100) { "claim $it about an omitted card" }
        val entries = SnapshotWriter.projectLines(project) {
            RecoverySnapshotPage(emptyList(), listOf("person") + claims)
        }
        val destination = tempFolder.newFile()
        destination.writeText("previous")
        val result = SnapshotWriter.writeEntries(sequenceOf(previous) + entries, destination, 400)
        assertTrue(result.truncated)
        assertTrue(result.compressedBytes <= 400)
        assertEquals(1, result.cardCount)
        val groups = SnapshotReader.readGroups(destination)
        assertEquals(2, groups.size)
        assertEquals("new card", groups.first().snapshot)
        val saved = groups.last().snapshot.lines()
        assertTrue(saved.size in 2..claims.size)
        assertEquals((listOf("person") + claims).take(saved.size), saved)
        assertEquals(0, groups.last().cardCount)
    }

    @Test
    fun anOversizedFinalRecordCannotPushTheBackupOverQuota() {
        val destination = tempFolder.newFile()
        val title = "card"
        val huge = (1..5000).joinToString(",")
        val result = SnapshotWriter.writeLines(sequenceOf(title, huge), destination, 400)
        assertTrue(result.truncated)
        assertTrue(result.compressedBytes <= 400)
        assertEquals(1, result.cardCount)
        assertEquals(listOf(title), readGzipLines(destination))
    }

    @Test
    fun ifNoRecordFitsThePreviousBackupSurvives() {
        val destination = tempFolder.newFile()
        destination.writeText("previous")
        val oversized = (1..5000).joinToString(",")
        val result = SnapshotWriter.writeLines(sequenceOf(oversized), destination, 400)
        assertTrue(result.truncated)
        assertEquals(0, result.cardCount)
        assertEquals("previous", destination.readText())
    }

    @Test
    fun writeLines_writesEveryLineInOrder_asValidGzippedJsonl() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")
        val lines = listOf("""{"card_id":"a"}""", """{"card_id":"b"}""", """{"card_id":"c"}""")

        val result = SnapshotWriter.writeLines(lines.asSequence(), destination, budgetBytes = 10_000_000)

        assertEquals(3, result.cardCount)
        assertFalse(result.truncated)
        assertEquals(destination.length(), result.compressedBytes)
        assertTrue(destination.isFile)
        assertEquals(lines, readGzipLines(destination))
    }

    @Test
    fun writeLines_stopsBeforeExceedingTheBudget_withoutOverExceedingIt() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")
        val lines = List(20) { """{"card_id":"card-$it","title":"Card number $it","body":"some body text"}""" }

        // A budget well below what all 20 lines need (measured via an unbounded run) but well
        // above what a handful need, so the run genuinely has to stop partway through rather
        // than at either extreme.
        val fullSize = SnapshotWriter.writeLines(
            lines.asSequence(),
            File(tempFolder.newFolder("probe"), "probe.jsonl.gz"),
            budgetBytes = 10_000_000,
        ).compressedBytes
        val budget = fullSize / 3

        val result = SnapshotWriter.writeLines(lines.asSequence(), destination, budget)

        assertTrue(result.truncated)
        assertTrue("expected some lines written, got ${result.cardCount}", result.cardCount > 0)
        assertTrue("expected fewer than all 20 lines written, got ${result.cardCount}", result.cardCount < 20)
        assertTrue(
            "compressed size ${result.compressedBytes} must not exceed the budget $budget",
            result.compressedBytes <= budget,
        )
        // What was written is an exact, uncorrupted prefix of the input -- not just "some
        // subset" or a truncated last line.
        assertEquals(lines.take(result.cardCount), readGzipLines(destination))
    }

    @Test
    fun writeLines_leavesAnExistingSnapshotUntouched_whenThereIsNothingToWrite() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")
        destination.writeBytes(byteArrayOf(1, 2, 3, 4))

        val result = SnapshotWriter.writeLines(emptySequence(), destination, budgetBytes = 1000)

        assertEquals(0, result.cardCount)
        assertFalse(result.truncated)
        assertEquals(listOf<Byte>(1, 2, 3, 4), destination.readBytes().toList())
    }

    @Test
    fun writeLines_createsNoFile_whenThereIsNothingToWriteAndNoneExistedBefore() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")

        SnapshotWriter.writeLines(emptySequence(), destination, budgetBytes = 1000)

        assertFalse(destination.exists())
        assertFalse(File(destination.parentFile, destination.name + ".tmp").exists())
    }

    @Test
    fun writeLines_leavesNoTempFileBehind_afterANormalSuccessfulWrite() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")

        SnapshotWriter.writeLines(sequenceOf("""{"card_id":"a"}"""), destination, budgetBytes = 10_000_000)

        assertFalse(File(destination.parentFile, destination.name + ".tmp").exists())
    }

    @Test
    fun writeLines_replacesAPreviousSnapshot_ratherThanAppendingOrMerging() {
        val destination = File(tempFolder.newFolder("snapshot"), "snapshot.jsonl.gz")
        SnapshotWriter.writeLines(sequenceOf("""{"card_id":"stale"}"""), destination, budgetBytes = 10_000_000)

        SnapshotWriter.writeLines(sequenceOf("""{"card_id":"fresh"}"""), destination, budgetBytes = 10_000_000)

        assertEquals(listOf("""{"card_id":"fresh"}"""), readGzipLines(destination))
    }
}
