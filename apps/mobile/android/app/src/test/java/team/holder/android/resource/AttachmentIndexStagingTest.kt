package team.holder.android.resource

import java.io.File
import java.util.concurrent.ExecutionException
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertThrows
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class AttachmentIndexStagingTest {
    @get:Rule
    val cache = TemporaryFolder()

    @Test
    fun rejectedWorkRemovesTheMovedCopyAndKeepsTheImportedAttachment() = runBlocking {
        val staged = cache.newFile("import").apply { writeText("private document") }
        val destination = File(cache.root, "index")
        var contentsAtEnqueue: String? = null

        val link = finishAttachmentImport("Invoice.pdf", "resource-id") {
            enqueueWithStagedAttachment(staged, destination) {
                contentsAtEnqueue = destination.readText()
                throw ExecutionException(IllegalStateException("WorkManager rejected the chain"))
            }
        }

        assertEquals("private document", contentsAtEnqueue)
        assertFalse(staged.exists())
        assertFalse(destination.exists())
        assertEquals("![Invoice](holder://resource/resource-id)", link)
    }

    @Test
    fun rejectedDuplicateLeavesTheEarlierWorkersCopyAndTheImportersFileAlone() {
        val staged = cache.newFile("import").apply { writeText("new import") }
        val destination = cache.newFile("index").apply { writeText("pending work") }
        val failure = IllegalStateException("WorkManager unavailable")

        val thrown = assertThrows(IllegalStateException::class.java) {
            enqueueWithStagedAttachment(staged, destination) { throw failure }
        }

        assertSame(failure, thrown)
        assertEquals("pending work", destination.readText())
        assertEquals("new import", staged.readText())
    }

    @Test
    fun failedMoveDoesNotGiveTheRequestOwnershipOfALaterFile() {
        val missing = File(cache.root, "missing")
        val destination = File(cache.root, "index")

        assertThrows(IllegalStateException::class.java) {
            enqueueWithStagedAttachment(missing, destination) {
                destination.writeText("another worker")
                error("Enqueue failed")
            }
        }

        assertEquals("another worker", destination.readText())
    }

    @Test
    fun acceptedWorkKeepsTheStagedBytesForOfflineIndexing() {
        val staged = cache.newFile("import").apply { writeText("offline document") }
        val destination = File(cache.root, "index")

        enqueueWithStagedAttachment(staged, destination) {
            assertEquals("offline document", destination.readText())
        }

        assertFalse(staged.exists())
        assertEquals("offline document", destination.readText())
    }
}
