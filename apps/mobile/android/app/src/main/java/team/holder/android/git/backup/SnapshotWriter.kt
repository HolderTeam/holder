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
import java.util.zip.GZIPInputStream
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
 * flush -- see [SnapshotWriter.writeEntries]'s doc comment for why this exists at all. Not meant
 * to be exact, just larger than that overhead ever plausibly is. */
private const val TRAILER_RESERVE_BYTES: Long = 64

/** Result of a [SnapshotWriter.writeLines] (or [SnapshotWriter.writeDeviceSnapshot]) run. */
data class SnapshotWriteResult(
    val cardCount: Int,
    val compressedBytes: Long,
    /** The size limit prevented some records from being saved. */
    val truncated: Boolean,
)

internal data class SnapshotEntry(val text: String, val isCard: Boolean)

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
     * Write complete records in order until the budget runs out. Core can restore a prefix
     * even if the omitted records include a claim's source or a person's preferred name.
     * Only replace the previous file once a nonempty, readable gzip is ready.
     */
    internal fun writeEntries(
        lines: Sequence<SnapshotEntry>,
        destination: File,
        budgetBytes: Long,
    ): SnapshotWriteResult {
        destination.parentFile?.mkdirs()
        val tempFile = File(destination.parentFile, destination.name + ".tmp")
        val prefix = File(destination.parentFile, destination.name + ".prefix.tmp")
        var recordCount = 0
        var cardCount = 0
        var lastWasCard = false
        var truncated = false
        try {
            val counting = CountingOutputStream(tempFile.outputStream())
            GZIPOutputStream(counting, /* syncFlush = */ true).use { gzip ->
                for (entry in lines) {
                    if (counting.bytesWritten >= budgetBytes - TRAILER_RESERVE_BYTES) {
                        truncated = true
                        break
                    }
                    gzip.write((entry.text + "\n").toByteArray(Charsets.UTF_8))
                    gzip.flush()
                    recordCount++
                    lastWasCard = entry.isCard
                    if (entry.isCard) cardCount++
                }
            }

            // A single large record can jump straight over the limit, even when it is
            // the final record. Only that case needs a second pass over the local file.
            val oversize = tempFile.length() > budgetBytes
            if (oversize && recordCount > 0) {
                truncated = true
                recordCount--
                if (lastWasCard) cardCount--
            }
            if (recordCount == 0) return SnapshotWriteResult(0, 0, truncated)
            val ready = if (oversize) {
                copyPrefix(tempFile, prefix, recordCount)
                prefix
            } else {
                tempFile
            }
            if (!ready.renameTo(destination)) throw IOException("Could not replace backup snapshot")
            return SnapshotWriteResult(cardCount, destination.length(), truncated)
        } finally {
            tempFile.delete()
            prefix.delete()
        }
    }

    private fun copyPrefix(source: File, destination: File, count: Int) {
        GZIPInputStream(source.inputStream()).bufferedReader(Charsets.UTF_8).use { reader ->
            GZIPOutputStream(destination.outputStream(), /* syncFlush = */ true).use { gzip ->
                repeat(count) {
                    val line = reader.readLine() ?: throw IOException("Incomplete backup snapshot")
                    gzip.write((line + "\n").toByteArray(Charsets.UTF_8))
                    gzip.flush()
                }
            }
        }
    }

    /** Core places people and claims before the card previews on each page. */
    internal fun projectLines(
        project: HolderProject,
        readPage: (String?) -> RecoverySnapshotPage,
    ): Sequence<SnapshotEntry> = sequence {
        var cursor: String? = null
        do {
            val page = readPage(cursor)
            val firstCard = page.lines.size - page.cards.size
            cursor = page.nextCursor
            for ((index, line) in page.lines.withIndex()) {
                val isCard = index >= firstCard
                val text = snapshotLine(project.projectId, project.name, project.privacyMode, line, isCard, page.commit, page.syncedCommit, project.isHome)
                yield(SnapshotEntry(text, isCard))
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

/** The outer wrapper carries project and preview information. Only Core decodes [line]. [commit] and [syncedCommit] are
 * those of its page: on every line, so that a backup that was cut short has them too. */
fun snapshotLine(
    projectId: String,
    projectName: String,
    privacyMode: String,
    line: String,
    isCard: Boolean = true,
    commit: String? = null,
    syncedCommit: String? = null,
    isHome: Boolean = false,
): String =
    JSONObject()
        .put("version", SNAPSHOT_LINE_VERSION)
        .put("project_id", projectId)
        .put("project_name", projectName)
        .put("privacy_mode", privacyMode)
        .put("line", line)
        .apply { if (!isCard) put("is_card", false) }
        .putOpt("commit", commit)
        .putOpt("synced_commit", syncedCommit)
        .apply { if (isHome) put("is_home", true) }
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
