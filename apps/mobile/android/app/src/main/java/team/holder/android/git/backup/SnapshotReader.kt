package team.holder.android.git.backup

import org.json.JSONObject
import java.io.File
import java.util.zip.GZIPInputStream

/** One source project's worth of records read back out of a snapshot file, ready to pass to
 * `HolderNative.restoreBackup` -- see [team.holder.android.ui.screens.RestoreBackupScreen]. */
data class SnapshotGroup(
    val projectName: String,
    val privacyMode: String,
    val cardCount: Int,
    /** The group's records in core's recovery snapshot encoding, one per line, as
     * [SnapshotWriter] got them from core: what core restores. */
    val snapshot: String,
    /** Everything here is in this commit's history in the original project. Null if that isn't known. */
    val commit: String? = null,
    /** The last commit that had synced when the backup was begun. Null if none had. */
    val syncedCommit: String? = null,
    /** It was that device's Home. */
    val isHome: Boolean = false,
)

/** What [SnapshotReader.read] found in a snapshot file. */
data class SnapshotContents(
    val groups: List<SnapshotGroup>,
    /**
     * Records this reader couldn't use: another [SNAPSHOT_LINE_VERSION], or a record missing
     * its project or card (e.g. a snapshot from before the current format). Text that isn't a
     * JSON record at all -- typically a last line cut off mid-write -- isn't counted.
     */
    val unreadableCards: Int,
)

/** The inverse of [SnapshotWriter]: reads a gzip-JSONL snapshot file back into one
 * [SnapshotGroup] per original project. */
object SnapshotReader {
    /** True if [destination] (see [snapshotFile]) exists and looks non-empty -- the cheap
     * check to run before doing the real work of reading it. */
    fun hasSnapshot(destination: File): Boolean = destination.isFile && destination.length() > 0

    /**
     * Reads [source] (gzip JSONL -- the format [SnapshotWriter.writeLines] produces) and
     * groups its lines back into one [SnapshotGroup] per original `project_id`, in first-seen
     * order. Grouping works with no separate per-project header record because every line
     * carries its `project_id`, `project_name` and `privacy_mode` (see [snapshotLine]).
     * The first record in a project supplies its name and privacy mode.
     *
     * A malformed or incomplete line (valid JSON but missing `project_id` or `line` or with
     * another [SNAPSHOT_LINE_VERSION], or not valid JSON at all -- e.g. the very last line of
     * a snapshot Auto Backup captured mid-write) is skipped, not fatal: a snapshot is a best-effort recovery aid, and one bad line
     * shouldn't sink everything else in it.
     *
     * Returns an empty list, rather than throwing, when [source] doesn't exist at all -- by far
     * the most common way this actually gets called: the manual "Restore from backup" button is
     * an always-available, unconditional entry point, so most real taps on it happen on a device
     * that has never had anything to restore. Without this, that ordinary case surfaced as a
     * raw `open failed: ENOENT (No such file or directory)` -- the internal file path and all --
     * instead of [RestoreBackupScreen]'s own friendly "No backup snapshot found on this device."
     * empty-groups message, which is exactly what this should look like instead.
     */
    fun readGroups(source: File): List<SnapshotGroup> = read(source).groups

    /** [readGroups], plus how many cards were there but couldn't be read, so the restore
     * screen can say "made by a different version of Holder" instead of "no backup found". */
    fun read(source: File): SnapshotContents {
        if (!hasSnapshot(source)) return SnapshotContents(emptyList(), unreadableCards = 0)
        var unreadable = 0

        val cardCounts = mutableMapOf<String, Int>()
        val order = mutableListOf<String>()
        val linesByProject = mutableMapOf<String, MutableList<String>>()
        val nameByProject = mutableMapOf<String, String>()
        val privacyByProject = mutableMapOf<String, String>()
        val commitByProject = mutableMapOf<String, String?>()
        val syncedByProject = mutableMapOf<String, String?>()
        val homes = mutableSetOf<String>()

        GZIPInputStream(source.inputStream()).bufferedReader(Charsets.UTF_8).useLines { lines ->
            for (line in lines) {
                if (line.isBlank()) continue
                val card = runCatching { JSONObject(line) }.getOrNull() ?: continue
                val projectId = card.optString("project_id").takeIf { it.isNotBlank() }
                val coreLine = card.optString("line").takeIf { it.isNotBlank() }
                if (card.optInt("version", SNAPSHOT_LINE_VERSION) != SNAPSHOT_LINE_VERSION ||
                    projectId == null || coreLine == null
                ) {
                    unreadable++
                    continue
                }

                // The project can have changed while it was read: its latest commit has all of it, and nothing in it is
                // older than what had synced at first.
                commitByProject[projectId] = card.optString("commit").takeIf { it.isNotBlank() }
                val records = linesByProject.getOrPut(projectId) {
                    syncedByProject[projectId] = card.optString("synced_commit").takeIf { it.isNotBlank() }
                    order.add(projectId)
                    nameByProject[projectId] = card.optString("project_name").ifBlank { "Restored project" }
                    if (card.optBoolean("is_home")) homes.add(projectId)
                    // If it isn't known, nothing should end up readable on a server by mistake.
                    privacyByProject[projectId] = card.optString("privacy_mode").ifBlank { "encrypted_git" }
                    mutableListOf()
                }
                records.add(coreLine)
                if (card.optBoolean("is_card", true)) {
                    cardCounts[projectId] = cardCounts.getOrDefault(projectId, 0) + 1
                }
            }
        }

        val groups = order.map { projectId ->
            val records = linesByProject.getValue(projectId)
            SnapshotGroup(
                projectName = nameByProject.getValue(projectId),
                privacyMode = privacyByProject.getValue(projectId),
                cardCount = cardCounts.getOrDefault(projectId, 0),
                snapshot = records.joinToString("\n"),
                commit = commitByProject[projectId],
                syncedCommit = syncedByProject[projectId],
                isHome = projectId in homes,
            )
        }
        return SnapshotContents(groups, unreadable)
    }
}
