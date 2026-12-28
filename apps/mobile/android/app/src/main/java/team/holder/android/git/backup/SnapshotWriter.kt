package team.holder.android.git.backup

import android.content.Context
import org.json.JSONObject
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.HolderSettings
import team.holder.android.contract.RecoverySnapshotPage
import java.io.File
import java.io.FilterOutputStream
import java.io.IOException
import java.io.OutputStream
import java.util.zip.GZIPOutputStream

/** 20 MiB: Android's Auto Backup app-data quota (25 MiB) minus 5 MiB reserved for
 * HolderSettings' own small preferences and everything else that quota has to share --
 * see backup-spike-2-snapshot.txt. */
const val SNAPSHOT_BUDGET_BYTES: Long = 20L * 1024 * 1024

/** Where the rolling snapshot file lives -- filesDir/backup/, a sibling to (deliberately not
 * inside) the files/holder/ directory data_extraction_rules.xml/backup_rules.xml exclude from
 * Auto Backup. Both rule files back up everything under filesDir *not* explicitly excluded
 * (backup_rules.xml through a whole-domain `<include>`), so this path needs no `<include>` of
 * its own -- it only has to stay out of that one exclusion. Cloud backup takes it only when
 * the transport encrypts with a client-side secret (issue #355): this is readable card text. [team.holder.android.git.backup.SnapshotReader] and everything that
 * reads a snapshot back (RestoreOffer, RestoreBackupScreen) looks for the file at this same
 * path. */
fun snapshotFile(context: Context): File = File(context.filesDir, "backup/snapshot.jsonl.gz")

/** Comfortably more than a gzip trailer (CRC32 + ISIZE, 8 bytes) plus whatever [GZIPOutputStream]'s
 * own [GZIPOutputStream.finish] emits closing out the deflate stream after the last synced
 * flush -- see [SnapshotWriter.writeLines]'s doc comment for why this exists at all. Not meant
 * to be exact, just larger than that overhead ever plausibly is. */
private const val TRAILER_RESERVE_BYTES: Long = 64

/** Result of a [SnapshotWriter.writeLines] (or [SnapshotWriter.writeDeviceSnapshot]) run. */
data class SnapshotWriteResult(
    val cardCount: Int,
    val compressedBytes: Long,
    /** True if writing stopped because the budget was reached before there were no more
     * cards left to write -- i.e. some of the device's cards didn't make it into this
     * snapshot. */
    val truncated: Boolean,
)

internal data class SnapshotEntry(val text: String, val isCard: Boolean, val requiresMore: Boolean = false)

data class SnapshotFreshness(val maxUpdatedAt: Long?, val hasPeople: Boolean)

/**
 * Writes the device's most-recently-updated cards as gzip-compressed JSONL into a single
 * rolling snapshot file -- the purpose-built export `backup-spike-2-snapshot.txt` measured
 * capacity for. Android's Auto Backup then picks the file up on its own schedule as an
 * ordinary app file (see backup_rules.xml / data_extraction_rules.xml for where it has to
 * live for that to happen).
 */
object SnapshotWriter {
    /** Write one project at a time in device order, retaining all of Core's records. */
    fun writeDeviceSnapshot(
        destination: File,
        budgetBytes: Long = SNAPSHOT_BUDGET_BYTES,
        pageSize: Int = 500,
    ): SnapshotWriteResult =
        writeEntries(
            HolderNative.listProjects().asSequence().flatMap { project ->
                projectLines(project) { cursor -> HolderNative.recoverySnapshotPage(project.projectId, cursor, pageSize) }
            },
            destination,
            budgetBytes,
        )

    /** Core sends people and claims before card previews. These records can change without
     * touching a card, so the card timestamp shortcut is safe only for card-only projects. */
    fun deviceFreshness(): SnapshotFreshness {
        val timestamps = HolderNative.listProjects().mapNotNull { project ->
            val page = HolderNative.recoverySnapshotPage(project.projectId, cursor = null, limit = 1)
            if (page.lines.size > page.cards.size) return SnapshotFreshness(null, hasPeople = true)
            page.cards.firstOrNull()?.updatedAt
        }
        return SnapshotFreshness(timestamps.maxOrNull(), hasPeople = false)
    }

    suspend fun regenerateAndRecordFreshness(context: Context): SnapshotWriteResult {
        val result = writeDeviceSnapshot(snapshotFile(context))
        deviceFreshness().maxUpdatedAt?.let { HolderSettings.setLastSnapshotMaxUpdatedAt(context, it) }
        return result
    }

    fun writeLines(lines: Sequence<String>, destination: File, budgetBytes: Long): SnapshotWriteResult =
        writeEntries(lines.map { SnapshotEntry(it, isCard = true) }, destination, budgetBytes)

    /**
     * Streams [lines] one per line into a gzip stream at [destination], stopping before
     * writing whichever line would push the compressed output over [budgetBytes] -- checked
     * after every line via a sync-flushing [GZIPOutputStream], not some fixed batch size, so a
     * handful of huge cards can't overshoot the budget just because they arrived in the same
     * "batch" as many small ones. A card written right up against the edge of the budget can
     * still land the file a little under [budgetBytes] rather than exactly at it (the next
     * card is what proves we're over, and it was never written) -- Auto Backup's own 5 MiB
     * margin above [SNAPSHOT_BUDGET_BYTES] absorbs that slack, this never needs to be exact.
     * Never buffers-then-recompresses the whole output to check its size -- that would make
     * writing a large snapshot quadratic in card count (the mistake avoided when the spike
     * scripts this reimplements were first written, see backup-spike-2-snapshot.txt).
     *
     * Writes to a temp file first, swapping it into place only once complete, so a crash or
     * low-storage failure mid-write can never leave a half-written (invalid gzip) file where
     * Auto Backup, or a later restore, would look for a valid one. Leaves any existing
     * [destination] untouched if [lines] turns out to be empty, rather than deleting a good
     * previous snapshot just because this run found nothing to write.
     */
    internal fun writeEntries(
        lines: Sequence<SnapshotEntry>,
        destination: File,
        budgetBytes: Long,
    ): SnapshotWriteResult {
        destination.parentFile?.mkdirs()
        val tempFile = File(destination.parentFile, destination.name + ".tmp")

        var cardCount = 0
        var wroteRecord = false
        var requiresMore = false
        var truncated = false
        val counting = CountingOutputStream(tempFile.outputStream())
        GZIPOutputStream(counting, /* syncFlush = */ true).use { gzip ->
            val iterator = lines.iterator()
            while (iterator.hasNext()) {
                // Checked against budgetBytes - TRAILER_RESERVE_BYTES, not budgetBytes itself:
                // counting.bytesWritten reflects the sync-flushed stream so far, but
                // GZIPOutputStream.close() (below, via .use{}) still has to append the gzip
                // trailer (CRC32 + ISIZE) after the last line is written, which this check
                // can't see coming. Reserving a little headroom keeps the *final* file under
                // budgetBytes, not just the last pre-trailer measurement.
                if (counting.bytesWritten >= budgetBytes - TRAILER_RESERVE_BYTES) {
                    truncated = true
                    break
                }
                val entry = iterator.next()
                gzip.write((entry.text + "\n").toByteArray(Charsets.UTF_8))
                gzip.flush()
                wroteRecord = true
                requiresMore = entry.requiresMore
                if (entry.isCard) cardCount++
            }
        }

        if (requiresMore && truncated) {
            tempFile.delete()
            throw IOException("Backup budget reached before all people and their references could be saved")
        }
        if (!wroteRecord) {
            tempFile.delete()
            return SnapshotWriteResult(cardCount = 0, compressedBytes = 0, truncated = false)
        }

        destination.delete()
        tempFile.renameTo(destination)
        return SnapshotWriteResult(
            cardCount = cardCount,
            compressedBytes = destination.length(),
            truncated = truncated,
        )
    }

    /** A claim can refer to a card on the final page. Only card-only projects are safe to
     * truncate at an arbitrary record boundary. Core owns the encoding inside each line. */
    internal fun projectLines(
        project: HolderProject,
        readPage: (String?) -> RecoverySnapshotPage,
    ): Sequence<SnapshotEntry> = sequence {
        var cursor: String? = null
        var hasPeople = false
        do {
            val page = readPage(cursor)
            val firstCard = page.lines.size - page.cards.size
            if (firstCard > 0) hasPeople = true
            cursor = page.nextCursor
            for ((index, line) in page.lines.withIndex()) {
                val isCard = index >= firstCard
                val text = snapshotLine(project.projectId, project.name, project.privacyMode, line, isCard)
                val more = cursor != null || index < page.lines.lastIndex
                yield(SnapshotEntry(text, isCard, requiresMore = hasPeople && more))
            }
        } while (cursor != null)
    }
}

/**
 * The version of this file's own line wrapper (the fields around [snapshotLine]'s `line`), on
 * every line rather than in a header so a snapshot cut off mid-write still says what it is.
 * Bump it when the wrapper changes in a way an older reader can't follow; [SnapshotReader]
 * treats any other version as unreadable rather than guessing. The card inside `line` has its
 * own format and version, which core checks on restore.
 *
 * Lines without a version are version 1 too: the wrapper was introduced unversioned
 * (November 2026) and only gained the field later, unchanged otherwise.
 */
const val SNAPSHOT_LINE_VERSION = 1

/** The outer wrapper carries project and preview information. Only Core decodes [line]. */
fun snapshotLine(
    projectId: String,
    projectName: String,
    privacyMode: String,
    line: String,
    isCard: Boolean = true,
): String =
    JSONObject()
        .put("version", SNAPSHOT_LINE_VERSION)
        .put("project_id", projectId)
        .put("project_name", projectName)
        .put("privacy_mode", privacyMode)
        .put("line", line)
        .apply { if (!isCard) put("is_card", false) }
        .toString()

/** Counts bytes actually written to [out] -- used to check the snapshot's real compressed
 * size against the budget without a separate stat()/length() call, which a still-open
 * [java.io.FileOutputStream] isn't guaranteed to reflect accurately mid-write. */
private class CountingOutputStream(out: OutputStream) : FilterOutputStream(out) {
    var bytesWritten = 0L
        private set

    override fun write(b: Int) {
        out.write(b)
        bytesWritten++
    }

    override fun write(b: ByteArray, off: Int, len: Int) {
        out.write(b, off, len)
        bytesWritten += len
    }
}
