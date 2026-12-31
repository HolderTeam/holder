// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

enum class ListProjectHistoryKind(val value: String) {
    CARD("card"),
    RESOURCE("resource"),
    LOCATION("location"),
    AI_DATA("ai_data"),
    PROJECT_SETTINGS("project_settings"),
    UNKNOWN("unknown"),
}

enum class CompareCardHistoryMode(val value: String) {
    SINCE("since"),
    CHANGE("change"),
}

/** One matching person, competing people, no match, or different answers among grouped card saves. */
enum class HistoryAttributionState(val value: String) {
    RESOLVED("resolved"),
    AMBIGUOUS("ambiguous"),
    UNKNOWN("unknown"),
    MIXED("mixed"),
}

/** What kind of object these paths belong to. */
enum class HistoryAffectedObjectKind(val value: String) {
    CARD("card"),
    RESOURCE("resource"),
    LOCATION("location"),
    AI_DATA("ai_data"),
    PROJECT_SETTINGS("project_settings"),
    UNKNOWN("unknown"),
}

/** The project's current interpretation of a Git author. It confers no access or proof of authorship. */
data class HistoryAttribution(
    /** One matching person, competing people, no match, or different answers among grouped card saves. */
    val state: HistoryAttributionState,
    /** The project Identity for a resolved author, otherwise null. */
    val identityId: String? = null,
    /** The resolved person's current live preferred name, or null if none is selected. */
    val displayName: String? = null,
)

/** The author recorded on a Git commit. */
data class HistoryAuthor(
    /** The author's name. */
    val name: String,
    /** The author's email address. */
    val email: String,
    /** A username suggested by a recognised no-reply address, or null. This does not establish account ownership. */
    val username: String? = null,
    /** Explicit project matches for the original name and email at author time. Absent on older servers and when the evidence is unavailable. For mixed autosaves inspect each save's attribution. */
    val attribution: HistoryAttribution? = null,
)

/** A changed path with any display details found in its historical version. */
data class HistoryAffectedPath(
    /** The path relative to the project root. */
    val path: String,
    /** A historical title, when available. */
    val title: String? = null,
    /** A historical detail, when available. */
    val detail: String? = null,
)

/** Paths changed together in one commit, grouped by Holder object kind. */
data class HistoryAffectedObject(
    /** What kind of object these paths belong to. */
    val kind: HistoryAffectedObjectKind,
    /** The changed paths, retained for existing clients. */
    val paths: List<String>,
    /** The changed paths with historical display details. */
    val items: List<HistoryAffectedPath>,
)

/** One Git commit affecting a project. */
data class ProjectActivity(
    /** The full commit object ID. */
    val oid: String,
    /** The commit's parents. */
    val parentOids: List<String>,
    /** The commit's author. */
    val author: HistoryAuthor,
    /** When the commit was authored. */
    val authoredAt: Long,
    /** When the commit was committed. */
    val committedAt: Long,
    /** The commit message. Where Git's history has only the ID of a card, file or storage location, this has its name. */
    val message: String,
    /** Changed paths grouped by Holder object kind. */
    val affectedObjects: List<HistoryAffectedObject>,
    /** Whether the commit has multiple parents. */
    val isMerge: Boolean,
)

/** One bounded page of project activity, newest first. */
data class ProjectHistoryPage(
    /** The project HEAD captured for this page; null for an empty repository. */
    val headOid: String? = null,
    /** The activities on this page, newest first. */
    val activities: List<ProjectActivity>,
    /** The cursor for another page; null at the end. */
    val nextCursor: String? = null,
    /** Whether History reached its bounded scan before the end. */
    val scanLimited: Boolean,
)

/** One exact commit saved for a card. */
data class CardHistorySave(
    /** The full commit ID. */
    val oid: String,
    /** The commit's parents. */
    val parentOids: List<String>,
    /** When the commit was authored. */
    val authoredAt: Long,
    /** When the commit was committed. */
    val committedAt: Long,
    /** The commit message. Where Git's history has only the ID of a card, file or storage location, this has its name. */
    val message: String,
    /** The entry's recorded author resolved at this save's own authored_at, when evidence is available. */
    val attribution: HistoryAttribution? = null,
)

/** One displayed card change, possibly grouping adjacent autosaves. */
data class CardHistoryEntry(
    /** The first commit in the entry. */
    val firstOid: String,
    /** The last commit in the entry. */
    val lastOid: String,
    /** Parents of the first commit. */
    val parentOids: List<String>,
    /** Direct parents represented on this page; omitted connections must not be inferred. */
    val visibleParentOids: List<String>,
    /** The author's name and email. */
    val author: HistoryAuthor,
    /** When the first commit was authored. */
    val startedAt: Long,
    /** When the last commit was committed. */
    val endedAt: Long,
    /** The kind of change shown: attached, detached, attachment_text and attachment_translation are events of the card's attachments. */
    val kind: String,
    /** A short description of the change. */
    val summary: String,
    /** The number of commits grouped in this entry. */
    val commitCount: Int,
    /** Whether this entry includes a merge commit. */
    val isMerge: Boolean,
    /** Exact saved commits in chronological order. */
    val saves: List<CardHistorySave>,
    /** For an attachment event, the attached resource. */
    val resourceId: String? = null,
    /** For a text or translation event, the saved text or translation to open. */
    val linkedResourceId: String? = null,
    /** For an attachment event, the first line of the file's text, else its file name; for an attachment that no longer exists, its label. */
    val resourceTitle: String? = null,
    /** For a translation event, the language translated into. */
    val language: String? = null,
)

/** One bounded page of saved card changes, newest first. */
data class CardHistoryPage(
    /** The project HEAD captured for this page; null for an empty repository. */
    val headOid: String? = null,
    /** The card changes on this page. */
    val entries: List<CardHistoryEntry>,
    /** The cursor for another page; null at the end. */
    val nextCursor: String? = null,
    /** Whether History reached its bounded scan before the end. */
    val scanLimited: Boolean,
)

/** A card's saved state at one commit, including an explicit absent state. */
data class CardHistoryVersion(
    /** Whether the card existed in this snapshot. */
    val exists: Boolean,
    /** The full commit ID. */
    val oid: String,
    /** The card's saved title, empty when absent. */
    val title: String,
    /** The card's saved body, empty when absent. */
    val body: String,
)

/** One line in a card comparison. */
data class CardHistoryDiffLine(
    /** Space for unchanged, plus for added, minus for removed. */
    val origin: String,
    /** The line's text. */
    val text: String,
    /** Its old line number; null for an addition. */
    val oldLine: Long? = null,
    /** Its new line number; null for a removal. */
    val newLine: Long? = null,
)

/** A bounded line comparison of two saved card states. */
data class CardHistoryComparison(
    /** The earlier state. */
    val before: CardHistoryVersion,
    /** The later state. */
    val after: CardHistoryVersion,
    /** A short description of the difference. */
    val summary: String,
    /** The tags Holder keeps for the card, outside its text, that it gained. Tags written in the text show in the lines. */
    val addedTags: List<String>,
    /** The tags Holder keeps for the card, outside its text, that it lost. */
    val removedTags: List<String>,
    /** The comparison's lines. */
    val lines: List<CardHistoryDiffLine>,
    /** Whether the line comparison was cut short. */
    val truncated: Boolean,
)

/** A card's state at a selected revision. */
data class CardHistorySnapshot(
    /** The card being inspected. */
    val cardId: String,
    /** The state at the selected commit. */
    val snapshot: CardHistoryVersion,
)

/** A card restored from a saved state by creating a new commit. */
data class CardHistoryRestoreResult(
    /** The restored card. */
    val cardId: String,
    /** The full commit ID of the selected historical snapshot. */
    val restoredFromOid: String,
    /** The full commit ID created by restoring it. */
    val resultOid: String,
    /** The card's title after restoration. */
    val title: String,
    /** When the restored card was updated. */
    val updatedAt: Long,
    /** When the restored card is in Trash; null when live. */
    val deletedAt: Long? = null,
)

/** A commit that created, removed or changed resource metadata against its first parent. */
data class ResourceHistoryRevision(
    /** The full commit ID. */
    val oid: String,
    /** The recorded author. */
    val author: HistoryAuthor,
    /** When the revision was committed. */
    val committedAt: Long,
    /** The commit message. Where Git's history has only the ID of a card, file or storage location, this has its name. */
    val message: String,
    /** Git author time used for attribution. Older servers return committed_at only. */
    val authoredAt: Long? = null,
)

/** A page of resource metadata revisions, newest first. */
data class ResourceHistoryPage(
    /** The project HEAD captured for this page. */
    val headOid: String? = null,
    /** Revisions changing the resource's type, label or metadata, including creation and deletion. */
    val revisions: List<ResourceHistoryRevision>,
    /** A cursor for another page. A page may be empty while more history remains. */
    val nextCursor: String? = null,
    /** Whether the Git walk reached its scan limit. */
    val scanLimited: Boolean,
)

/** A resource's saved descriptive metadata. */
data class ResourceHistoryMetadata(
    /** The kind of resource at the selected commit. */
    val type: String,
    /** The saved name of the resource. */
    val label: String,
    /** Names and their ordered values at the selected commit. */
    val metadata: Map<String, List<String>>,
)

/** A resource's descriptive metadata at one saved revision. */
data class ResourceHistorySnapshot(
    /** The resource being inspected. */
    val resourceId: String,
    /** The full commit ID. */
    val oid: String,
    /** The saved type, label and metadata, or null if the resource did not exist at the commit. */
    val snapshot: ResourceHistoryMetadata? = null,
)

/** A new commit restoring an existing resource's saved descriptive metadata. */
data class ResourceHistoryRestoreResult(
    /** The resource whose metadata was restored. */
    val resourceId: String,
    /** The full commit ID of the selected metadata snapshot. */
    val restoredFromOid: String,
    /** The full commit ID created by restoring it. */
    val resultOid: String,
)

/** The project's Git history cannot be read right now. */
class HistoryUnavailableException(message: String) : ContractException(5031, message)

/** This device cannot use the encrypted project's key to read its history. */
class HistoryKeyUnavailableException(message: String) : ContractException(4093, message)

/** A commit ID prefix matches more than one revision; use a longer prefix or the full ID. */
class RevisionAmbiguousException(message: String) : ContractException(4094, message)

/** The bounded History response would exceed 2 MiB. */
class HistoryResponseTooLargeException(message: String) : ContractException(4130, message)

/** The history operations of core's C API. Each fails with a [ContractException]. */
object History {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Return bounded, cursor-paginated Git activities for a project.
     * Each commit groups its changed paths by Holder object kind. Unrecognised paths remain visible as unknown.
     * A missing decryption key is HistoryKeyUnavailable; other history read failures are HistoryUnavailable.
     */
    external fun listProjectHistory(
        contextHandle: Long,
        projectId: String,
        limit: Int = 50,
        cursor: String? = null,
        kind: ListProjectHistoryKind? = null,
    ): ProjectHistoryPage

    /**
     * List saved history for a card.
     * Returns commits reachable from the captured project HEAD that changed the card. Adjacent autosaves may be
     * grouped into one displayed entry.
     */
    external fun listCardHistory(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        limit: Int = 50,
        cursor: String? = null,
    ): CardHistoryPage

    /**
     * Compare saved card versions or one revision's change.
     * In since mode, compares the selected before and after snapshots. In change mode, compares the first parent
     * of to_oid with to_oid. A root commit has a previously nonexistent card as its before state; a merge uses only
     * its first parent.
     */
    external fun compareCardHistory(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        toOid: String,
        fromOid: String? = null,
        mode: CompareCardHistoryMode = CompareCardHistoryMode.SINCE,
    ): CardHistoryComparison

    /** Read a card snapshot at a selected revision, including an explicit absent state. */
    external fun getCardHistorySnapshot(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        oid: String,
    ): CardHistorySnapshot

    /**
     * Restore a card to a saved snapshot.
     * Restores the complete snapshot as a new commit, preserving the old history. Lifecycle rules still apply:
     * restoring a trashed snapshot promotes live children, and restoring a live snapshot places the card under a
     * reachable parent.
     */
    external fun restoreCardHistorySnapshot(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        oid: String,
    ): CardHistoryRestoreResult

    /**
     * List saved metadata revisions for a resource.
     * Returns commits reachable from project HEAD whose first-parent change created or removed the resource
     * or changed its type, label or metadata, as well as explicit metadata restores. Asset and placement changes
     * alone do not make a metadata revision.
     * The resource need not be present at HEAD. A page can be empty with a continuation cursor.
     */
    external fun listResourceHistory(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
        limit: Int = 50,
        cursor: String? = null,
    ): ResourceHistoryPage

    /** Read a resource snapshot at a selected revision, including an explicit absent state. */
    external fun getResourceHistorySnapshot(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
        oid: String,
    ): ResourceHistorySnapshot

    /**
     * Restore saved metadata to an existing resource.
     * Replaces the resource's type, label and complete metadata as a new commit, preserving previous revisions.
     * Keeps the resource's current assets, placements and links. The resource must exist both now and at the
     * selected revision. A successful restore is recorded even when the selected metadata already matches.
     */
    external fun restoreResourceHistorySnapshot(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
        oid: String,
    ): ResourceHistoryRestoreResult
}
