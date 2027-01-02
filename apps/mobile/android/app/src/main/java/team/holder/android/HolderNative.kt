package team.holder.android

import android.content.Context
import team.holder.android.contract.CardMoveToProject
import team.holder.android.contract.CardsMoved
import team.holder.android.contract.Home
import team.holder.android.contract.HomeDevice
import team.holder.android.contract.HomeJoinProgress
import team.holder.android.contract.HomeToJoin
import team.holder.android.contract.Card
import team.holder.android.contract.CardConnections
import team.holder.android.contract.CardConnectionsRequest
import team.holder.android.contract.CardKeyphrases
import team.holder.android.contract.CardKeyphrasesRequest
import team.holder.android.contract.TermStatistics
import team.holder.android.contract.TermStatisticsRequest
import team.holder.android.contract.ProjectCardActivity
import team.holder.android.contract.CardListItem
import team.holder.android.contract.CardBreadcrumbKind
import team.holder.android.contract.HierarchyInvalidException
import team.holder.android.contract.CardMetadata
import team.holder.android.contract.CardMove
import team.holder.android.contract.CardSummary
import team.holder.android.contract.CardMoveIntent
import team.holder.android.contract.CardReferenceResolveDataStatus
import team.holder.android.contract.CardReferenceResolveRequest
import team.holder.android.contract.CardReferenceResolveRequestScope
import team.holder.android.contract.CardUpdate
import team.holder.android.contract.CardVersionToKeep
import team.holder.android.contract.MergeTextRequest
import team.holder.android.contract.Text
import team.holder.android.editor.CardText
import team.holder.android.editor.StoredCard
import team.holder.android.contract.Cards
import team.holder.android.contract.Change
import team.holder.android.contract.ConflictComparison
import team.holder.android.contract.ConflictResolution
import team.holder.android.contract.ProjectDevice
import team.holder.android.contract.TrashConflictCopyRequest
import team.holder.android.contract.ConflictCopyLinkTarget
import team.holder.android.contract.ConflictCopyLinkTargetTargetType
import team.holder.android.contract.ConflictCopyMilestoneChoice
import team.holder.android.contract.ConflictCopyTagChoice
import team.holder.android.contract.ConflictCopyChildChoice
import team.holder.android.contract.ConflictCopyBacklinkSource
import team.holder.android.contract.SeparateConflictCopyRequest
import team.holder.android.contract.ConflictCopy
import team.holder.android.contract.ConflictException
import team.holder.android.contract.DeleteProjectTrashItemType
import team.holder.android.contract.EmptyTrashType
import team.holder.android.contract.ListCardsCardType
import team.holder.android.contract.ListCardsOrder
import team.holder.android.contract.ListCardsParent
import team.holder.android.contract.NewCard
import team.holder.android.contract.HOME_PROJECT_NAME
import team.holder.android.contract.Page
import team.holder.android.contract.BackupRestore
import team.holder.android.contract.BackupRestorePrivacyMode
import team.holder.android.contract.Runtime
import team.holder.android.contract.UserWork
import team.holder.android.contract.UserWorkHosts
import team.holder.android.contract.DatabaseRebuildReport
import team.holder.android.contract.RecoverySnapshotPage
import team.holder.android.git.backup.RestoreOutcome
import team.holder.android.git.backup.SnapshotGroup
import team.holder.android.contract.RecoverySnapshotRestore
import team.holder.android.contract.RecoverySnapshotRestorePrivacyMode
import team.holder.android.contract.Search
import team.holder.android.contract.Trash
import team.holder.android.contract.TrashCardChildren
import team.holder.android.contract.CardHistoryRestoreResult
import team.holder.android.contract.CardHistoryVersion
import team.holder.android.contract.CompareCardHistoryMode
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.asSharedFlow
import team.holder.android.contract.Git
import team.holder.android.contract.LinkSourceType
import team.holder.android.contract.LinkTargetType
import team.holder.android.contract.Links
import team.holder.android.contract.NewLink
import team.holder.android.contract.NewLinkTargetType
import team.holder.android.contract.NotFoundException
import team.holder.android.contract.RemoveCardLinkTargetType
import team.holder.android.contract.History
import team.holder.android.contract.HistoryAttribution
import team.holder.android.contract.ListProjectsOrder
import team.holder.android.contract.Locations
import team.holder.android.contract.Maintenance
import team.holder.android.contract.Milestone
import team.holder.android.contract.MilestoneDate
import team.holder.android.contract.MilestoneUpdate
import team.holder.android.contract.Milestones
import team.holder.android.contract.NewMilestone
import team.holder.android.contract.NewProject
import team.holder.android.contract.NewStorageLocation
import team.holder.android.contract.NewStorageLocationProvider
import team.holder.android.contract.NewProjectPrivacyMode
import team.holder.android.contract.Project
import team.holder.android.contract.ProjectSettingsUpdate
import team.holder.android.contract.ProjectUpdate
import team.holder.android.contract.Projects
import team.holder.android.contract.PullPhase
import team.holder.android.contract.PushOptions
import team.holder.android.contract.PushPhase
import team.holder.android.contract.Recovery
import team.holder.android.contract.RecoveryTokenExportRequest
import team.holder.android.contract.RecoveryTokenExportRequestPurpose
import team.holder.android.contract.RecoveryTokenImportRequest
import team.holder.android.contract.RemoteTest
import team.holder.android.contract.GitServerKey
import team.holder.android.contract.RemoteTestResultStatus
import team.holder.android.contract.Resource
import team.holder.android.contract.Resources
import team.holder.android.contract.AssetImportRequest
import team.holder.android.contract.DeferredPdfOcr
import team.holder.android.contract.ExtractionSource
import team.holder.android.resource.drive.GoogleDriveConnection
import team.holder.android.resource.s3.S3Connection
import team.holder.android.contract.AutomaticExtraction
import team.holder.android.contract.Extraction
import team.holder.android.contract.AttachmentSummary
import team.holder.android.contract.Extractions
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.contract.MissingProject
import team.holder.android.contract.NewTranslation
import team.holder.android.contract.PinnedExtraction
import team.holder.android.contract.Translation
import team.holder.android.resource.readSavedAttachmentExtraction
import team.holder.android.resource.readSavedPdfTranslations
import java.io.File
import java.time.Instant
import java.time.LocalDate
import java.time.OffsetDateTime
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter

data class HolderProject(
    val projectId: String,
    val name: String,
    val gitRemoteUrl: String?,
    val privacyMode: String,
    /** This device's Home, whatever it is called. */
    val isHome: Boolean = false,
    /** False for a Home, this device's or another's: it is private to one person. */
    val canBeShared: Boolean = true,
)

/** Home, or, on a device that has none yet, a project called that. */
fun List<HolderProject>.home(): HolderProject? =
    firstOrNull { it.isHome } ?: firstOrNull { it.name == HOME_PROJECT_NAME }

/** Home first, then the rest in the order they came. */
fun List<HolderProject>.homeFirst(): List<HolderProject> {
    val home = home()
    return sortedByDescending { it == home }
}

data class HolderCard(
    val cardId: String,
    val projectId: String,
    val title: String,
    val parentCardId: String?,
    val createdAt: Long,
    val updatedAt: Long,
    /** Manual sibling order set by Flowboard's drag-to-reorder on desktop; defaults to
     * creation order (each new card gets a higher sort_key than its existing siblings)
     * until someone explicitly rearranges them. Scoped to cards sharing the same
     * parentCardId -- not comparable across siblings of different parents. */
    val sortKey: Double,
    val deletedAt: Long? = null,
    /** Number of non-deleted direct children, set only when the query that produced this
     * card was asked for it (see [HolderNative.queryCards]'s includeChildCounts); every other
     * card-returning call leaves this null rather than paying for a count nobody asked for. */
    val childCount: Int? = null,
)

/** One page of cards, and where the next starts; null when this is the last. */
data class HolderCardPage(val cards: List<HolderCard>, val nextCursor: String?)

/** Cards made, and cards last changed other than by being made, over some days. */
data class HolderCalendarCards(val created: List<HolderCard>, val updated: List<HolderCard>)

data class HolderTrashedCard(val cardId: String, val title: String, val deletedAt: Long)

data class HolderOutgoingLink(
    val toCardId: String,
    val toType: String,
    val kind: String,
    val label: String?,
    val toTitle: String?,
)

data class HolderBacklink(
    val fromCardId: String,
    val kind: String,
    val label: String?,
    val fromTitle: String?,
)

data class HolderCardRef(
    val cardId: String,
    val title: String,
)

/** The cards around one: edited just after and before it in its project, and beside it among
 * its siblings. */
data class HolderCardNeighbours(
    val newer: HolderCardRef?,
    val older: HolderCardRef?,
    val nextSibling: HolderCardRef?,
    val previousSibling: HolderCardRef?,
)

/** Result of [HolderNative.resolveCardReference] -- mirrors holder-core's
 * CardReferenceResolver::resolve (full-id, then id-prefix, then case-sensitive exact-title). */
sealed interface CardReferenceResolution {
    data class Resolved(val matchKind: String, val card: HolderCardReferenceCandidate) : CardReferenceResolution
    data class Ambiguous(val matchKind: String, val candidates: List<HolderCardReferenceCandidate>) : CardReferenceResolution
    object NotFound : CardReferenceResolution
}

data class HolderCardReferenceCandidate(val cardId: String, val title: String, val deletedAt: Long?)

/** Board move actions. TO_PROJECT_ROOT appends to the top level using the contract's TO_END intent. */
enum class CardPlacementIntent { INTO, BEFORE, AFTER, TO_START, TO_END, LEFT, RIGHT, UP_LEVEL, TO_PROJECT_ROOT }

/** Result of [HolderNative.moveCard] -- the card's new placement, same shape holder-daemon's
 * /move route already returns. [revision] is the card's updated_at after the move. */
data class HolderCardMoveResult(
    val cardId: String,
    val parentCardId: String?,
    val sortKey: Double,
)

data class HolderCardLinks(
    val outgoing: List<HolderOutgoingLink>,
    val backlinks: List<HolderBacklink>,
    /** Hierarchy (parent_card_id), shown automatically -- not editable through
     * addCardLink/removeCardLink. Null at the root of a project. */
    val parent: HolderCardRef?,
    val children: List<HolderCardRef>,
) {
    /** Only these targets can be opened or removed by the card navigation controls. */
    val outgoingCards = outgoing.filter { it.toType == "card" }
}

/** A card's tags, and those of them [HolderNative.removeCardTag] would remove. */
data class HolderCardTags(
    val tags: List<String>,
    val removable: List<String>,
)

data class HolderTagCount(
    val tag: String,
    val count: Int,
)

data class HolderLinkKind(
    val id: String,
    val forward: String,
    val reverse: String,
)

data class HolderSearchResult(
    val cardId: String,
    val title: String,
    val snippet: String,
)

data class HolderMilestone(
    val milestoneId: String,
    val cardId: String,
    val startAt: Long,
    val endAt: Long?,
    val allDay: Boolean,
    val kind: String?,
    val description: String?,
    val createdAt: Long,
    val updatedAt: Long,
    /** Only populated by listMilestonesInRange (the Calendar query) -- null from
     * listCardMilestones, where the caller already knows which card this is. */
    val cardTitle: String? = null,
    /** The role of the date shown as startAt. "start" for milestones made in the apps; one made
     * elsewhere (the CLI's due=2026-12-01, say) can have no single start, and is shown by its
     * earliest date whose role it holds only once. */
    val role: String = "start",
    /** Whether endAt belongs to this milestone's shown date: true only when it is shown by its
     * start and has at most one end. Otherwise there is no end to show or to change. */
    val hasSpan: Boolean = true,
) {
    /** What to call it: its kind, or else the role of a date other than start ("Due"). */
    val displayKind: String?
        get() = kind?.takeIf { it.isNotBlank() }
            ?: role.takeIf { it != "start" && it.isNotBlank() }
                ?.replace('_', ' ')?.replaceFirstChar { it.uppercaseChar() }
}

/** A tri-state value for [HolderNative.updateCardMilestone]'s clearable fields (endAt/kind/
 * description): [Unset] leaves the field unchanged, [Clear] explicitly nulls it, [Value] sets
 * it. Mirrors CardStore::MilestoneUpdate's has_*-flag semantics on the native side. */
sealed class OptionalLong {
    object Unset : OptionalLong()
    object Clear : OptionalLong()
    data class Value(val value: Long) : OptionalLong()
}

/** String counterpart of [OptionalLong], for endAt/kind/description-shaped string fields. */
sealed class OptionalString {
    object Unset : OptionalString()
    object Clear : OptionalString()
    data class Value(val value: String) : OptionalString()
}

/** One editing-session-grouped history entry (one saved card revision, e.g. one autosave). */
data class HolderCardHistorySave(
    val oid: String,
    val parentOids: List<String>,
    val authoredAt: Long,
    val committedAt: Long,
    val message: String,
    val attribution: HistoryAttribution? = null,
)

/** Who to show as an author: the name, and the username when it says something more. */
internal fun authorLabel(name: String, username: String?): String =
    if (username == null || username == name) name else "$name (@$username)"

/** One row of card_id's history timeline: either a single structural event (creation, move,
 * trash, restore, merge...) or a burst of ordinary same-author saves grouped into one editing
 * session -- see HISTORY_TOOL_PLAN.md's grouping rules. [saves] is chronological, first grouped
 * save to last; a single-commit entry still carries exactly one. */
data class HolderCardHistoryEntry(
    val firstOid: String,
    val lastOid: String,
    val parentOids: List<String>,
    /** Direct parents also present as another entry in this same page -- a missing link may
     * cross filtered history or a page boundary and must never be drawn as a direct connection. */
    val visibleParentOids: List<String>,
    val authorName: String,
    val authorEmail: String,
    val startedAt: Long,
    val endedAt: Long,
    val kind: String,
    val summary: String,
    val commitCount: Int,
    val isMerge: Boolean,
    val saves: List<HolderCardHistorySave>,
    val attribution: HistoryAttribution? = null,
    val authorUsername: String? = null,
)

/** One page of [HolderNative.listCardHistory], most-recent entry first. */
data class HolderCardHistoryPage(
    /** The commit OID HEAD pointed at when this page was loaded -- callers must keep using this
     * exact OID for later "Since this version" comparisons rather than a live/moving HEAD, so an
     * autosave landing after this call cannot silently change what a caller believes it sees. */
    val headOid: String?,
    val entries: List<HolderCardHistoryEntry>,
    val nextCursor: String?,
    /** True if the underlying scan hit its bound before finishing this page -- nextCursor still
     * lets the caller continue rather than presenting an incomplete timeline as complete. */
    val scanLimited: Boolean,
)

/** A card's read-only state at one specific commit, as returned by [HolderNative.compareCardHistory]. */
data class HolderCardHistoryVersion(
    /** False for the state before a card's creation event -- there is no earlier version. */
    val exists: Boolean,
    val oid: String,
    val title: String,
    val body: String,
)

data class HolderCardHistoryDiffLine(
    /** One of " " (unchanged), "+" (added), or "-" (removed). */
    val origin: String,
    val text: String,
    val oldLine: Long?,
    val newLine: Long?,
)

data class HolderCardHistoryComparison(
    val from: HolderCardHistoryVersion,
    val to: HolderCardHistoryVersion,
    val summary: String,
    val lines: List<HolderCardHistoryDiffLine>,
    /** True if the diff hit its bounded line count/length and was shortened. */
    val truncated: Boolean,
    /** The tags Holder keeps for the card, outside its text, that it gained and lost. */
    val addedTags: List<String> = emptyList(),
    val removedTags: List<String> = emptyList(),
)

/** A storage location a project's Resources/Assets can be placed in -- e.g. a Google Drive
 * folder. `configuration` is provider-specific and portable (git-synced, per-project); it
 * holds public locators like a Drive folder id, never secrets -- see AndroidStorageProvider
 * for where the actual OAuth/API credentials live instead. */
data class HolderLocation(
    val locationId: String,
    val projectId: String,
    val name: String,
    val provider: String,
    val configuration: Map<String, String>,
    val createdAt: Long,
    val updatedAt: Long,
)

data class HolderPlacement(
    val placementId: String,
    val locationId: String,
    val encoding: String,
    val storedByteSize: Long,
    val createdAt: Long,
)

data class HolderAsset(
    val assetId: String,
    val resourceId: String,
    val originalFilename: String,
    val mediaType: String,
    val byteSize: Long,
    val plaintextSha256: String,
    val createdAt: Long,
    val updatedAt: Long,
    val placements: List<HolderPlacement>,
)

data class HolderResource(
    val resourceId: String,
    val projectId: String,
    val type: String,
    val label: String,
    val createdAt: Long,
    val updatedAt: Long,
    val assets: List<HolderAsset>,
)

data class HolderAssetImportResult(
    val resourceId: String,
    val assetId: String,
    val duplicateReused: Boolean,
    val linkCreated: Boolean,
)

data class GitTestRemoteResult(
    val status: String,
    val remoteHasHead: Boolean,
    val errorMessage: String?,
    /** The server's key, when this phone doesn't know it or knows another: see [HolderNative.trustGitServer]. */
    val server: GitServerKey? = null,
)

data class GitPushResult(
    val status: String,
    val aheadCount: Int,
    val behindCount: Int,
    val errorMessage: String?,
)

data class GitPullResult(
    val status: String,
    val errorMessage: String?,
    val conflictsResolved: Int,
)

/** A card a pull kept both devices' versions of: [originalCardId] and its preserved copy. */
data class HolderConflictCopy(
    val projectId: String,
    val originalCardId: String,
    val originalTitle: String,
    val copyCardId: String,
    val copyTitle: String,
)

/** What became of the copy after [HolderNative.keepConflictResult] saved the chosen version. */
enum class ConflictKeepOutcome { COPY_IN_TRASH, COPY_KEPT_SEPARATELY, COPY_STILL_TO_REVIEW }

/** A conflict copy's own title: without the "(conflicted copy)" Holder adds to tell it apart. */
fun conflictCopyBaseTitle(copyTitle: String): String =
    copyTitle.replace(Regex("""\s*\(conflicted copy\)\s*$"""), "").ifBlank { copyTitle }

/** See [HolderNative.conflictCopiesArrived]. */
data class ConflictCopiesArrived(val projectId: String, val count: Int)

/** See [HolderNative.cardVersionsKept]. */
data class CardVersionsKept(val projectId: String, val copyCardId: String)

data class GitSyncStatus(
    val lastPushAt: Long?,
    val lastPullAt: Long?,
    val uncommittedChangesCount: Int,
    val unpushedCommitsCount: Int,
    val lastPushStatus: String?,
    val lastPullStatus: String?,
    val lastSyncError: String?,
    val conflictCopies: List<ConflictCopy> = emptyList(),
)

data class GitSyncIfDueResult(
    val pullAttempted: Boolean,
    val pullStatus: String?,
    val pullError: String?,
    /** The number of local versions actually preserved, even if a later step failed. */
    val pullConflictsResolved: Int,
    val pushAttempted: Boolean,
    val pushStatus: String?,
    val pushError: String?,
)

data class GitSyncNowResult(
    val pullAttempted: Boolean,
    val pullStatus: String?,
    val pullError: String?,
    /** Non-zero only when pullStatus is "succeeded" after a divergent remote -- Holder's
     * remote-wins conflict merge, not a user-facing merge tool. */
    val pullConflictsResolved: Int,
    val pushAttempted: Boolean,
    val pushStatus: String?,
    val pushError: String?,
    val pushAheadCount: Int,
    val pushBehindCount: Int,
    val pushLocalHeadCommit: String?,
)

data class EncryptionCheckResult(
    val privacyMode: String,
    val ok: Boolean,
    val checkedFiles: Int,
    val unsafeFiles: Int,
    val unsafePaths: List<String>,
    val message: String,
)

data class RecoveryTokenExportResult(
    val projectId: String,
    val keyId: String,
    val recoveryToken: String,
)

data class RecoveryTokenImportGlobalResult(
    val projectId: String,
    val projectCreated: Boolean,
    val remoteHintPresent: Boolean,
    val remoteConfigured: Boolean,
    val remoteError: String?,
    val pullStatus: String,
    val pullError: String?,
)

/**
 * Kotlin -> JNI -> C ABI -> libholder boundary. Opens a single native
 * holder_context on first use (see initialize) and keeps it open for the
 * app's lifetime instead of reopening the SQLite store on every call.
 */
object HolderNative {
    private val loadError: Throwable? = runCatching {
        System.loadLibrary("holder_jni")
    }.exceptionOrNull()

    /**
     * Gives core's SQLite somewhere to put temporary files. A large statement (deleting a
     * project with many cards, a big sort) spills to a temporary file, and SQLite looks for one
     * in SQLITE_TMPDIR, TMPDIR, /var/tmp, /usr/tmp, /tmp and then the working directory. An app
     * may have none of those writable: on a moto g(6) plus (Android 9) it fell back to the
     * read-only root and failed with "disk I/O error" (SQLITE_IOERR_GETTEMPPATH, EROFS). SQLite
     * reads the variable once, when it first starts, so this must run before any native call
     * that opens a database. SQLITE_TMPDIR rather than TMPDIR: only SQLite reads it.
     */
    private fun configureSqliteTempDir(context: Context) {
        runCatching {
            val dir = File(context.cacheDir, "sqlite-tmp").apply { mkdirs() }
            android.system.Os.setenv("SQLITE_TMPDIR", dir.absolutePath, true)
        }
    }

    /** Every native call runs on one of six lanes, each a thread with its own holder-core
     * context (see [NativeLane]), split the way holder-daemon splits its request lanes:
     * - [saveLane]: every write, in the order the user made them, so a slow write (each one is
     *   a Git commit) never holds up what's on screen;
     * - [readLane]: what the screen needs now; it sees only committed data, never a write
     *   that's still in progress on the save lane;
     * - [documentLane]: PDF saved text and pinned translation lookups.
     * - [backgroundLane]: Git network work, history, backup snapshots, encryption and opening
     *   attachments (whose storage provider may be on the network), so none of it blocks the
     *   others.
     * - [uploadLane]: storing attachments, and moving cards that have them to another project, one
     *   at a time. A large one on a slow connection takes
     *   minutes, which sync and history mustn't wait for.
     * - [derivedLane]: derived data, such as term statistics and keyphrases, at a low thread
     *   priority. Core stops its work between small pieces while the save lane is busy (see
     *   [UserWork]), so a save waits at most one piece; and it waits behind no Git work.
     * Writes on different lanes are ordered by SQLite, and Git work on one project by core's
     * per-repository lock. */
    // Projects are listed in pages of the contract's largest page.
    private const val PROJECT_PAGE = 1000

    private val saveLane = NativeLane("holder-save").apply { afterCall = { onLocalChange?.invoke() } }

    /** Called after each write this app makes (every call on the save lane is one), so the app
     * can sync it soon; see GitSyncScheduler.syncSoon. */
    @Volatile
    var onLocalChange: (() -> Unit)? = null
    private val readLane = NativeLane("holder-read")
    private val documentLane = NativeLane("holder-document")
    private val backgroundLane = NativeLane("holder-background")
    private val uploadLane = NativeLane("holder-upload")
    private val derivedLane = NativeLane("holder-derived", android.os.Process.THREAD_PRIORITY_BACKGROUND)
    private val lanes = listOf(saveLane, readLane, documentLane, backgroundLane, uploadLane, derivedLane)

    /** People's work, as core's derived work sees it: anything queued or running on the save lane. */
    private val userWork = object : UserWork {
        override fun waiting(): Boolean = saveLane.busy
    }

    /** Makes derived work, on any lane, give way to the save lane; tests call it to restore it. */
    internal fun registerUserWork() = UserWorkHosts.registerUserWork(userWork)

    /** Runs [block] with the open context's handle on the save lane, for calls to the generated
     * contract client (team.holder.android.contract), which take the handle first. The app goes
     * through HolderNative's own functions; ContractClientIntegrationTest uses this. */
    internal fun <T> onContract(block: (Long) -> T): T = saveLane.call(block)

    private val projectDataChanges = MutableSharedFlow<String>(
        extraBufferCapacity = 16,
        onBufferOverflow = BufferOverflow.DROP_OLDEST,
    )

    /**
     * Project IDs whose cards changed underneath the app: a pull (Sync now, a background sync,
     * a recovery pull) moved the project's commit. Screens that stay composed reload from this
     * rather than showing what was there before (issue #104). Emitted from whatever thread ran
     * the sync, including GitSyncWorker's.
     */
    val projectDataChanged: SharedFlow<String> = projectDataChanges.asSharedFlow()

    private val conflictCopyArrivals = MutableSharedFlow<ConflictCopiesArrived>(
        extraBufferCapacity = 16,
        onBufferOverflow = BufferOverflow.DROP_OLDEST,
    )

    /** A pull (foreground or background) kept both devices' versions of some cards as
     * conflict copies to review. MainActivity offers to review them while Holder is open. */
    val conflictCopiesArrived: SharedFlow<ConflictCopiesArrived> = conflictCopyArrivals.asSharedFlow()

    private val keptVersions = MutableSharedFlow<CardVersionsKept>(
        extraBufferCapacity = 16,
        onBufferOverflow = BufferOverflow.DROP_OLDEST,
    )

    /** Saving a card clashed with a change made elsewhere, so both versions were kept. MainActivity
     * offers to compare them. */
    val cardVersionsKept: SharedFlow<CardVersionsKept> = keptVersions.asSharedFlow()

    internal fun notifyConflictCopiesArrived(projectId: String, count: Int) {
        conflictCopyArrivals.tryEmit(ConflictCopiesArrived(projectId, count))
    }

    /** Publishes [projectId] on [projectDataChanged]. Internal so tests can stand in for a sync. */
    internal fun notifyProjectDataChanged(projectId: String) {
        projectDataChanges.tryEmit(projectId)
    }

    /** The project's current commit, or null when unknown (no commits yet, or unreadable). */
    private fun headOid(contextHandle: Long, projectId: String): String? =
        runCatching { History.listProjectHistory(contextHandle, projectId, limit = 1).headOid }.getOrNull()

    /** [headOid] on the background lane, for tests. */
    internal fun projectHead(projectId: String): String? = backgroundLane.call { headOid(it, projectId) }

    /**
     * Runs [pull] (on the background lane, with [contextHandle]) and reports whether it changed
     * the project: a successful pull after which the commit moved, or whose before/after commit
     * couldn't be read. A local save landing on the save lane meanwhile also moves the commit;
     * that only costs one extra reload.
     */
    private inline fun <T> watchingHead(
        contextHandle: Long,
        projectId: String,
        pull: () -> T,
        pullSucceeded: (T) -> Boolean,
    ): Pair<T, Boolean> {
        val before = headOid(contextHandle, projectId)
        val result = pull()
        if (!pullSucceeded(result)) return result to false
        val after = headOid(contextHandle, projectId)
        return result to (before == null || after == null || before != after)
    }

    @Volatile
    private var isOpen = false

    /** Set only by tests that use their own store: while set, [initialize] opens no other, even
     * while Holder is closed, so a background worker can't open the app's store mid-test. */
    @Volatile
    internal var pinnedDataDir: File? = null

    /** Background workers whose body is running; see [asWorker]. */
    internal val activeWorkers = java.util.concurrent.atomic.AtomicInteger()

    /** Runs a background worker's body, counted in [activeWorkers] until it has exited, so a
     * test can wait for workers on the app's store before opening its own. */
    internal inline fun <T> asWorker(body: () -> T): T {
        activeWorkers.incrementAndGet()
        try {
            return body()
        } finally {
            activeWorkers.decrementAndGet()
        }
    }

    /** True once [initialize] has opened the native store (and until [close]). */
    val isInitialized: Boolean get() = isOpen

    /** Set once by [initialize], reused by [selectGitSignerForProject] -- the native signer
     * can be re-registered any number of times after the context is first opened (each project
     * gets its own alias), and every one of those re-registrations needs the same homedir
     * [team.holder.android.git.GitIdentity.registerWithNative] was originally given. */
    @Volatile
    private var dataDir: File? = null

    fun version(): String {
        loadError?.let {
            return "native load failed: ${it.message ?: it::class.java.simpleName}"
        }

        return runCatching {
            Runtime.version().version
        }.getOrElse {
            "native call failed: ${it.message ?: it::class.java.simpleName}"
        }
    }

    /**
     * Opens the native store (once; safe to call again) and, on a device with no project,
     * makes Home with core's welcome card (the contract's ensure_home_project).
     *
     * Blocks, sometimes for seconds: the first open rebuilds the database from the project
     * files when it's missing or out of date. Call it off the main thread.
     */
    @Synchronized
    fun initialize(context: Context, dataDir: File, schemaSql: String) {
        loadError?.let { throw it }
        // Opening another store while one is open would quietly keep the first: a test's own
        // store swapped for the app's, or the reverse.
        this.dataDir?.takeIf { isOpen && it.canonicalFile != dataDir.canonicalFile }?.let {
            throw IllegalStateException("Holder is already open on $it, not $dataDir")
        }
        pinnedDataDir?.takeIf { it.canonicalFile != dataDir.canonicalFile }?.let {
            throw IllegalStateException("Holder is pinned to $it, not $dataDir")
        }
        configureSqliteTempDir(context)

        if (!isOpen) {
            // Recovery of encrypted projects needs the platform keyring before
            // holder_context_open can reconstruct the SQLite projection. Registration
            // remains best-effort here: a plain profile does not need it, while core
            // will fail closed if reconstruction actually needs an unavailable key.
            runCatching { team.holder.android.keyring.AndroidKeyringStore.registerWithNative(context) }
            // Android's C++ library has no time-zone database, so core's calendar asks java.time.
            team.holder.android.time.AndroidTimeZones.register()
            // Core divides Chinese, Japanese and Thai into words only with ICU's dictionaries.
            team.holder.android.text.AndroidTextSegmenter.register()
            registerUserWork()
            team.holder.android.git.TrustedCertificates.register(context)
            // Before the store opens, as opening it can commit: each change names who made it.
            team.holder.android.git.github.GitHubGitSignIn.register(context)
            // WorkManager can open the store in a fresh process before any Activity starts.
            GoogleDriveConnection.registerProvider(context)
            S3Connection.registerProvider(context)
            // One context per lane, opened one after another: the first open may rebuild the
            // database, and the others then find it healthy.
            try {
                for (lane in lanes) {
                    lane.attach(Runtime.contextOpen(dataDir.absolutePath, schemaSql))
                }
            } catch (failure: Throwable) {
                closeLanes()
                throw failure
            }
            isOpen = true
            this.dataDir = dataDir
            // Best-effort, and deliberately not project-scoped here: this just points libgit2
            // at dataDir for ~/.ssh/known_hosts and installs *some* signer so the context has
            // one at all; selectGitSignerForProject re-registers with the right per-project
            // alias immediately before any actual git network operation, which is what
            // matters. Only the background lane does Git network work, so only it needs one.
            backgroundLane.call {
                runCatching { team.holder.android.git.GitIdentity.registerWithNative(it, dataDir) }
            }
            nameThisPhone(context)
        }
        // Opening isn't a change unless it made Home: every sync worker run opens Holder.
        val home = saveLane.callWithoutChange { Projects.ensureHomeProject(it) }
        if (home.project != null) onLocalChange?.invoke()
        rememberHome()
    }

    /** The projects that have been this phone's Home, in the order they were. Written at each start, so
     * that it's there before one goes. */
    private val homes: File? get() = dataDir?.resolve("homes-of-this-phone")

    private fun homesSoFar(): List<String> =
        homes?.takeIf { it.isFile }?.let { file -> runCatching { file.readLines() }.getOrNull() }.orEmpty().filter { it.isNotBlank() }

    @Synchronized
    private fun rememberHome() {
        runCatching {
            val home = listProjects().firstOrNull { it.isHome }?.projectId ?: return
            if (home !in homesSoFar()) homes?.appendText("$home\n")
        }
    }

    /** Where to save a card written for [projectId]: that project, or this phone's Home if it was the
     * Home before and has become part of this one. An editor can be open meanwhile, or have left a
     * recovery copy. */
    fun projectToSaveIn(projectId: String): String {
        val past = homesSoFar()
        if (past.size < 2 || projectId !in past) return projectId
        val projects = listProjects()
        if (projects.any { it.projectId == projectId }) return projectId
        return projects.firstOrNull { it.isHome }?.projectId ?: projectId
    }

    /**
     * Reconstructs Holder's disposable SQLite projection from the Git-backed
     * project files. The native context is closed for the swap and reopened
     * before this method returns, including after a dry run.
     */
    @Synchronized
    fun rebuildDatabase(
        context: Context,
        dataDir: File,
        schemaSql: String,
        dryRun: Boolean = false,
    ): DatabaseRebuildReport {
        loadError?.let { throw it }
        configureSqliteTempDir(context)
        var primaryFailure: Throwable? = null
        return try {
            close()
            // As in initialize(), let holder-core decide whether a missing keyring
            // is material for the projects being reconstructed.
            runCatching { team.holder.android.keyring.AndroidKeyringStore.registerWithNative(context) }
            Runtime.databaseRebuild(dataDir.absolutePath, schemaSql, dryRun)
        } catch (failure: Throwable) {
            primaryFailure = failure
            throw failure
        } finally {
            try {
                initialize(context, dataDir, schemaSql)
            } catch (reopenFailure: Throwable) {
                if (primaryFailure != null) {
                    primaryFailure.addSuppressed(reopenFailure)
                } else {
                    throw reopenFailure
                }
            }
        }
    }

    /** Closes the native store. Safe to call even if it was never opened. Waits for calls
     * already queued on each lane to finish first, so a context is never closed under a call
     * that's still using it; calls queued after this fail as not initialized. */
    @Synchronized
    fun close() {
        isOpen = false
        closeLanes()
    }

    private fun closeLanes() {
        for (lane in lanes) {
            lane.detach { Runtime.contextDestroy(it) }
        }
    }

    fun listProjects(): List<HolderProject> {
        val result = ArrayList<HolderProject>()
        readLane.call { context ->
            var count: Int
            do {
                val page = Projects.listProjects(context, order = ListProjectsOrder.UPDATED_AT_DESC,
                                                 limit = PROJECT_PAGE, offset = result.size)
                count = page.size
                page.forEach { project ->
                    result.add(HolderProject(project.projectId, project.name,
                        project.gitRemoteUrl, project.privacyMode.value,
                        project.isHome, project.canBeShared))
                }
            } while (count == PROJECT_PAGE)
        }
        return result
    }

    /** Each project's card count and when a card in it last changed, by project ID: what the
     * project list shows under each name, kept apart from [HolderProject], which is the project
     * itself. */
    fun listProjectActivity(): Map<String, ProjectCardActivity> = readLane.call { context ->
        Projects.listProjectActivity(context).associateBy { it.projectId }
    }

    /** The person's projects whose cards aren't on this device, and why. */
    fun listMissingProjects(): List<MissingProject> = readLane.call { Projects.listMissingProjects(it) }

    /** Those they removed from their list, on all their devices. [openMissingProject] brings one back. */
    fun listRemovedProjects(): List<MissingProject> =
        readLane.call { Projects.listMissingProjects(it, removed = true) }

    /** Removes one that isn't here from the person's list, on all their devices. */
    fun removeMissingProject(projectId: String) {
        saveLane.call { Projects.removeMissingProject(it, projectId) }
    }

    /** Opens a project from Home's list here, such as one deleted from this device. */
    fun openMissingProject(projectId: String): HolderProject =
        fromContractProject(saveLane.call { Projects.openMissingProject(it, projectId) })

    /** For the list of devices in Home, which Core adds this phone to when Home syncs. The key is the one
     * for the person's own servers. When it can't be read, what was said before stays: saying there's none
     * would take it off the list. */
    private fun nameThisPhone(context: Context) {
        runCatching {
            val key = team.holder.android.git.keyFingerprint(team.holder.android.git.GitIdentity.sshPublicKeyLine())
            backgroundLane.callWithoutChange { Home.nameThisDevice(it, deviceName(context), key) }
        }.onFailure { android.util.Log.w("HolderNative", "couldn't note this phone's name: ${it::class.java.simpleName}") }
    }

    /** The devices that use the person's Home. */
    fun listHomeDevices(): List<HomeDevice> = readLane.call { Home.listHomeDevices(it) }

    /** Takes one off the list, on all their devices once Home has synced. It doesn't lock it out. */
    fun removeHomeDevice(deviceId: String): List<HomeDevice> = saveLane.call { Home.removeHomeDevice(it, deviceId) }

    /** Puts one back that was taken off by mistake. */
    fun restoreHomeDevice(deviceId: String): List<HomeDevice> = saveLane.call { Home.restoreHomeDevice(it, deviceId) }

    /** Makes the Home its person already has this phone's Home too. See UseMyHome.kt. */
    fun useProjectAsHome(projectId: String): HolderProject {
        // It syncs both Homes, so not on the save lane. The lane has one SSH key at a time: two Homes
        // that each need their own can't become one here yet. Signed in to GitHub, they can.
        val home = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            Projects.useProjectAsHome(it, projectId)
        }
        rememberHome()
        onLocalChange?.invoke()
        return fromContractProject(home)
    }

    /** Finishes joining a Home whose cards are here, if the app was stopped before it could. Uses the network if this
     * phone's own syncs: its other devices are told first. Throws if that can't be done yet; the next time tries again. */
    fun finishJoiningHome() {
        val before = listProjects().firstOrNull { it.isHome }?.projectId
        saveLane.callWithoutChange { Projects.ensureHomeProject(it) }
        val joined = homeBeingJoined()
        val finished = runCatching {
            if (joined != null && listProjects().any { it.isHome && !it.gitRemoteUrl.isNullOrBlank() }) useProjectAsHome(joined)
        }
        rememberHome()
        val now = listProjects().firstOrNull { it.isHome }?.projectId
        finished.getOrThrow()
        if (now == null || now == before) return
        // Open screens still show the one that has gone, and its cards have yet to be sent.
        notifyProjectDataChanged(now)
        onLocalChange?.invoke()
    }

    /** The Home that this phone has joined and whose cards aren't here yet, if any. The note is
     * Core's: kJoinedHomePath in home/UseHome.h. */
    fun homeBeingJoined(): String? = readLane.call { Projects.listProjects(it, limit = 1000) }
        .firstOrNull { File(it.rootPath, ".git/holder-joined-home").exists() }?.projectId

    // Joining the Home of the person's other device. All on the background lane: the attempt is its
    // context's, and waits for the network. No screen may use it until the exchange is checked (#1014).

    fun readHomeCode(code: String): HomeToJoin = backgroundLane.callWithoutChange { Home.readHomeCode(it, code) }

    fun askToJoinHome(code: String, deviceName: String) = backgroundLane.callWithoutChange {
        dataDir?.let { dir -> runCatching { team.holder.android.git.GitIdentity.registerWithNative(it, dir) } }
        Home.askToJoinHome(it, code, deviceName)
    }

    fun checkJoiningHome(confirmed: Boolean): HomeJoinProgress =
        backgroundLane.call { Home.checkJoiningHome(it, confirmed) }

    fun stopJoiningHome() = backgroundLane.callWithoutChange { Home.stopJoiningHome(it) }

    internal fun listCardsPage(
        projectId: String,
        parent: ListCardsParent? = null,
        tag: String? = null,
        order: ListCardsOrder = ListCardsOrder.CARD_ID_ASC,
        limit: Int = 200,
        cursor: String? = null,
        includeContent: Boolean = false,
        includeChildCount: Boolean = false,
    ): Page<CardListItem> = readLane.call { context ->
        Cards.listCards(context, projectId, parent, tag, order, limit, cursor, includeContent, includeChildCount)
    }

    /** One page of a Board level: the live cards directly under [parentCardId] (the top level when
     * null), in sibling order with child counts, from [cursor] (null for the first page). */
    fun boardLevelPage(projectId: String, parentCardId: String?, cursor: String?, limit: Int = 100): HolderCardPage {
        val parent = parentCardId?.let { ListCardsParent.CardId(it) } ?: ListCardsParent.Roots
        val page = readLane.call {
            Cards.listCards(it, projectId, parent, order = ListCardsOrder.SORT_KEY_ASC, limit = limit,
                cursor = cursor, includeChildCount = true)
        }
        return HolderCardPage(
            cards = page.items.map { card ->
                HolderCard(
                    cardId = card.cardId,
                    projectId = card.projectId,
                    title = card.title,
                    parentCardId = card.parentCardId,
                    createdAt = card.createdAt,
                    updatedAt = card.updatedAt,
                    sortKey = card.sortKey,
                    deletedAt = card.deletedAt,
                    childCount = card.childCount,
                )
            },
            nextCursor = page.nextCursor,
        )
    }

    /** One page of the project's live cards in [order], from [cursor] (null for the first page),
     * for the plain card list (issue #720). */
    fun cardPage(projectId: String, order: ListCardsOrder, cursor: String?, limit: Int = 100): HolderCardPage {
        val page = readLane.call { Cards.listCards(it, projectId, order = order, limit = limit, cursor = cursor) }
        return HolderCardPage(
            cards = page.items.map { card ->
                HolderCard(
                    cardId = card.cardId,
                    projectId = card.projectId,
                    title = card.title,
                    parentCardId = card.parentCardId,
                    createdAt = card.createdAt,
                    updatedAt = card.updatedAt,
                    sortKey = card.sortKey,
                    deletedAt = card.deletedAt,
                )
            },
            nextCursor = page.nextCursor,
        )
    }

    /** One Board level: the live cards directly under [parentCardId] (the top level when null),
     * in sibling order, each with its live child count. Only that level is read, however large
     * the project (issue #720). */
    fun listBoardLevel(projectId: String, parentCardId: String?): List<HolderCard> {
        val parent = parentCardId?.let { ListCardsParent.CardId(it) } ?: ListCardsParent.Roots
        val result = ArrayList<HolderCard>()
        readLane.call { context ->
            var cursor: String? = null
            do {
                val page = Cards.listCards(context, projectId, parent, order = ListCardsOrder.SORT_KEY_ASC,
                    limit = 500, cursor = cursor, includeChildCount = true)
                page.items.mapTo(result) { card ->
                    HolderCard(
                        cardId = card.cardId,
                        projectId = card.projectId,
                        title = card.title,
                        parentCardId = card.parentCardId,
                        createdAt = card.createdAt,
                        updatedAt = card.updatedAt,
                        sortKey = card.sortKey,
                        deletedAt = card.deletedAt,
                        childCount = card.childCount,
                    )
                }
                cursor = page.nextCursor
            } while (cursor != null)
        }
        // A sync reordering the level between two pages can repeat a card (or briefly skip one,
        // until the sync's refresh reloads the level); a repeated ID would crash the Board's list.
        return result.distinctBy { it.cardId }
    }

    /** Counts the live cards directly under [cardId], AI cards and threads included. */
    fun countCardChildren(projectId: String, cardId: String): Int = readLane.call { context ->
        val parent = ListCardsParent.CardId(cardId)
        var count = 0
        var cursor: String? = null
        do {
            val page = Cards.listCards(context, projectId, parent, limit = 500, cursor = cursor,
                cardType = ListCardsCardType.ANY)
            count += page.items.size
            cursor = page.nextCursor
        } while (cursor != null)
        count
    }

    /** The cards around [cardId], from core rather than from every card in the project. */
    fun cardNeighbours(projectId: String, cardId: String): HolderCardNeighbours {
        val around = readLane.call { Cards.getCardNeighbours(it, projectId, cardId) }
        fun CardSummary?.ref() = this?.let { HolderCardRef(it.cardId, it.title) }
        return HolderCardNeighbours(around.newer.ref(), around.older.ref(), around.nextSibling.ref(), around.previousSibling.ref())
    }

    /** [cardId]'s path from the top level as (cardId, title), ending with the card itself; null
     * when it's gone, trashed or no longer reachable from the top level. */
    fun cardPath(projectId: String, cardId: String): List<Pair<String, String>>? = try {
        readLane.call { Cards.getCardBreadcrumbs(it, projectId, cardId) }
            .filter { it.kind == CardBreadcrumbKind.CARD }
            .map { it.id to it.title }
    } catch (_: NotFoundException) {
        null
    } catch (_: HierarchyInvalidException) {
        null
    }

    fun listCards(projectId: String): List<HolderCard> {
        val result = ArrayList<HolderCard>()
        readLane.call { context ->
            var cursor: String? = null
            do {
                val page = Cards.listCards(context, projectId, order = ListCardsOrder.SORT_KEY_ASC, limit = 5000, cursor = cursor)
                result.ensureCapacity(result.size + page.items.size)
                page.items.forEach { card ->
                    result.add(HolderCard(
                        cardId = card.cardId,
                        projectId = card.projectId,
                        title = card.title,
                        parentCardId = card.parentCardId,
                        createdAt = card.createdAt,
                        updatedAt = card.updatedAt,
                        sortKey = card.sortKey,
                        deletedAt = card.deletedAt,
                        childCount = card.childCount,
                    ))
                }
                cursor = page.nextCursor
            } while (cursor != null)
        }
        return result
    }

    /** Fetches one live card's metadata in its project. */
    fun getCard(projectId: String, cardId: String): HolderCard {
        val card = readLane.call { Cards.getCardMetadata(it, projectId, cardId) }
        return fromContractMetadata(card)
    }

    fun getCardContent(projectId: String, cardId: String): String =
        readLane.call { Cards.getCard(it, projectId, cardId) }.content

    /** One live card's text, and which state of the card it is. */
    fun getStoredCard(projectId: String, cardId: String): StoredCard =
        storedCard(readLane.call { Cards.getCard(it, projectId, cardId) })

    /** Resolves a [[wikilink]]-style reference (a card id, an unambiguous id prefix, or a
     * case-sensitive exact title) the same way holder-daemon/holderctl do. scope defaults
     * to 0 (live cards only), matching holder::model::CardScope::Live. */
    fun resolveCardReference(projectId: String, reference: String, scope: Int = 0): CardReferenceResolution {
        val request = CardReferenceResolveRequest(projectId, reference, CardReferenceResolveRequestScope.entries[scope])
        val result = readLane.call { Cards.resolveCardReference(it, request) }
        return when (result.status) {
            CardReferenceResolveDataStatus.RESOLVED -> CardReferenceResolution.Resolved(
                matchKind = requireNotNull(result.matchKind),
                card = requireNotNull(result.card).let { HolderCardReferenceCandidate(it.cardId, it.title, it.deletedAt) },
            )
            CardReferenceResolveDataStatus.AMBIGUOUS -> CardReferenceResolution.Ambiguous(
                matchKind = requireNotNull(result.matchKind),
                candidates = requireNotNull(result.candidates).map {
                    HolderCardReferenceCandidate(it.cardId, it.title, it.deletedAt)
                },
            )
            CardReferenceResolveDataStatus.NOT_FOUND -> CardReferenceResolution.NotFound
        }
    }

    /** Recovery records for [team.holder.android.git.backup.SnapshotWriter]. People and claims
     * precede the cards. Start with a null cursor and follow [RecoverySnapshotPage.nextCursor]
     * even on pages with no card previews. */
    fun recoverySnapshotPage(projectId: String, cursor: String?, limit: Int): RecoverySnapshotPage =
        backgroundLane.call { Recovery.readRecoverySnapshot(it, projectId, cursor, limit) }

    /** Restores [snapshot] into a new project. Core assigns fresh IDs to people, claims, cards,
     * resources and locations and remaps their references. An invalid snapshot leaves no project. */
    fun restoreRecoverySnapshot(
        projectName: String,
        privacyMode: String,
        snapshot: String,
        commitMessage: String,
    ): HolderProject {
        val mode = RecoverySnapshotRestorePrivacyMode.entries.singleOrNull { it.value == privacyMode }
            ?: RecoverySnapshotRestorePrivacyMode.ENCRYPTED_GIT
        val request = RecoverySnapshotRestore(projectName, mode, snapshot, commitMessage)
        return fromContractProject(saveLane.call { Recovery.restoreRecoverySnapshot(it, request) })
    }

    /** Brings back [group] as the device that made the backup had it. What is here already is never changed. */
    fun restoreBackup(group: SnapshotGroup, commitMessage: String): RestoreOutcome.Success {
        val request = BackupRestore(
            projectName = group.projectName,
            privacyMode = BackupRestorePrivacyMode.entries.singleOrNull { it.value == group.privacyMode }
                ?: BackupRestorePrivacyMode.ENCRYPTED_GIT,
            isHome = group.isHome,
            snapshot = group.snapshot,
            commit = group.commit,
            syncedCommit = group.syncedCommit,
            commitMessage = commitMessage,
        )
        val restored = saveLane.call { Recovery.restoreBackup(it, request) }
        return RestoreOutcome.Success(fromContractProject(restored.project), restored.addedCards, restored.cardsInTrash)
    }

    /** A missing privacy mode means encrypted_git, matching the contract, Desktop and Home. */
    fun createProject(name: String, privacyMode: String? = null): HolderProject {
        val mode = privacyMode?.let { value -> NewProjectPrivacyMode.entries.single { it.value == value } }
            // The contract's default, as on Desktop and for Home: encrypted unless asked otherwise.
            ?: NewProjectPrivacyMode.ENCRYPTED_GIT
        return fromContractProject(createProjectContract(NewProject(name = name, privacyMode = mode)))
    }

    internal fun createProjectContract(project: NewProject): Project =
        saveLane.call { Projects.createProject(it, project) }

    fun getProject(projectId: String): HolderProject =
        fromContractProject(readLane.call { Projects.getProject(it, projectId) })

    fun renameProject(projectId: String, name: String): HolderProject =
        fromContractProject(saveLane.call { Projects.updateProject(it, projectId, ProjectUpdate(name = name)) })

    /** Whether Git's history of a project includes card titles, which its Git server can then read. */
    fun cardTitlesInGitHistory(projectId: String): Boolean =
        readLane.call { Projects.getProjectSettings(it, projectId) }.cardTitlesInGitHistory

    fun setCardTitlesInGitHistory(projectId: String, included: Boolean): Boolean =
        saveLane.call {
            Projects.updateProjectSettings(it, projectId, ProjectSettingsUpdate(cardTitlesInGitHistory = included))
        }.cardTitlesInGitHistory

    fun deleteProject(projectId: String) {
        saveLane.call { Projects.deleteProject(it, projectId) }
    }

    private fun fromContractProject(project: Project) = HolderProject(
        project.projectId, project.name, project.gitRemoteUrl, project.privacyMode.value,
        project.isHome, project.canBeShared,
    )

    fun createCard(projectId: String, title: String, content: String, parentCardId: String? = null): HolderCard =
        fromContractCard(createContractCard(projectId, title, content, parentCardId))

    fun createStoredCard(projectId: String, title: String, content: String, parentCardId: String?): StoredCard =
        storedCard(createContractCard(projectId, title, content, parentCardId))

    private fun createContractCard(projectId: String, title: String, content: String, parentCardId: String?): Card =
        saveLane.call {
            Cards.createCard(it, projectId, NewCard(title = title, content = content, parentCardId = parentCardId))
        }

    /** Saves text written from [baseRevision], merged with any change made to the card since; a
     * ConflictException if they clash. An empty title keeps the card's current one. */
    fun updateCard(projectId: String, cardId: String, text: CardText, baseRevision: String): StoredCard =
        storedCard(saveLane.call {
            Cards.updateCard(
                it, projectId, cardId,
                CardUpdate(title = text.title.ifEmpty { null }, content = text.content, baseRevision = baseRevision),
            )
        })

    /** Saves [text] and keeps the version it replaces as a conflict copy, which [cardVersionsKept] reports. */
    fun keepBothCardVersions(projectId: String, cardId: String, text: CardText, replacedRevision: String): StoredCard {
        val kept = saveLane.call {
            Cards.keepBothCardVersions(
                it, projectId, cardId,
                CardVersionToKeep(replacedRevision, title = text.title.ifEmpty { null }, content = text.content),
            )
        }
        kept.copyCard?.let { keptVersions.tryEmit(CardVersionsKept(projectId, it.cardId)) }
        return storedCard(kept.card)
    }

    /** Two edits of one text, merged line by line; null if they clash. */
    fun mergeText(base: String, mine: String, theirs: String): String? =
        Text.mergeText(MergeTextRequest(base, mine, theirs)).text

    /** Resolves and applies a placement intent to cardId within
     * projectId, via holder-core's CardPlacementResolver (see that class for the full
     * algorithm/error vocabulary this shares with holder-daemon's /move route). [targetCardId]
     * is required for [CardPlacementIntent.INTO]/[CardPlacementIntent.BEFORE]/
     * [CardPlacementIntent.AFTER] and ignored otherwise. [parentCardId] is an optional override
     * for [CardPlacementIntent.TO_START]/[CardPlacementIntent.TO_END]/[CardPlacementIntent.LEFT]/
     * [CardPlacementIntent.RIGHT]; when omitted, cardId's current parent is used.
     * [CardPlacementIntent.TO_PROJECT_ROOT] appends to the project's top level. Driven by
     * Board mode's per-card move menu and its drag-to-reorder handle -- see CardListScreen. */
    fun moveCard(
        projectId: String,
        cardId: String,
        intent: CardPlacementIntent,
        targetCardId: String? = null,
        parentCardId: String? = null,
    ): HolderCardMoveResult {
        val move = if (intent == CardPlacementIntent.TO_PROJECT_ROOT) {
            CardMove(intent = CardMoveIntent.TO_END, parentCardId = Change.Clear)
        } else {
            CardMove(
                intent = CardMoveIntent.valueOf(intent.name),
                targetCardId = targetCardId,
                parentCardId = parentCardId?.let { Change.Set(it) } ?: Change.Keep,
            )
        }
        val card = saveLane.call { Cards.moveCard(it, projectId, cardId, move) }
        return HolderCardMoveResult(cardId = card.cardId, parentCardId = card.parentCardId, sortKey = card.sortKey)
    }

    /** Moves a card, with the cards below it, to another project, where each gets a new ID.
     * Attached files are fetched and stored again, so it runs on the upload lane, once what was
     * being saved is. */
    fun moveCardToProject(projectId: String, cardId: String, targetProjectId: String): CardsMoved {
        saveLane.callWithoutChange { }
        val moved = uploadLane.call {
            Cards.moveCardToProject(it, projectId, cardId, CardMoveToProject(targetProjectId))
        }
        onLocalChange?.invoke()
        return moved
    }

    /** Soft-deletes (trashes) a card; it stops appearing in listCards until restored or purged. */
    fun deleteCard(
        projectId: String,
        cardId: String,
        children: TrashCardChildren = TrashCardChildren.PROMOTE,
    ) {
        saveLane.call { Cards.trashCard(it, projectId, cardId, children) }
    }

    fun listTrashedCards(projectId: String): List<HolderTrashedCard> =
        readLane.call { Trash.listTrash(it, projectId, type = "card") }.map { item ->
            HolderTrashedCard(
                cardId = requireNotNull(item.cardId),
                title = requireNotNull(item.title),
                deletedAt = item.deletedAt,
            )
        }

    /** Restores a trashed card so it reappears in listCards. Fails if cardId isn't trashed. */
    fun restoreCard(projectId: String, cardId: String): HolderCard =
        fromContractCard(saveLane.call { Cards.restoreCard(it, projectId, cardId) })

    /** Permanently deletes a trashed card. Irreversible. Fails if cardId isn't trashed. */
    fun purgeCard(projectId: String, cardId: String) {
        saveLane.call { Trash.deleteProjectTrashItem(it, projectId, DeleteProjectTrashItemType.CARD, cardId) }
    }

    fun emptyCardTrash(projectId: String) {
        saveLane.call { Trash.emptyTrash(it, projectId, EmptyTrashType.CARD) }
    }

    /** cardId's editing-session-grouped history within projectId's repository, most-recent
     * entry first, cursor-paginated (cursor null for the first page; for a later page, pass
     * back the previous response's nextCursor). Follows both cardId's live and Trash paths
     * automatically. Never mutates the repository, index, working tree, or database. */
    fun listCardHistory(
        projectId: String,
        cardId: String,
        cursor: String? = null,
        limit: Int = 50,
    ): HolderCardHistoryPage {
        val page = backgroundLane.call { History.listCardHistory(it, projectId, cardId, limit, cursor) }
        return HolderCardHistoryPage(
            headOid = page.headOid,
            entries = page.entries.map { entry ->
                HolderCardHistoryEntry(
                    firstOid = entry.firstOid,
                    lastOid = entry.lastOid,
                    parentOids = entry.parentOids,
                    visibleParentOids = entry.visibleParentOids,
                    authorName = entry.author.name,
                    authorUsername = entry.author.username,
                    authorEmail = entry.author.email,
                    attribution = entry.author.attribution,
                    startedAt = entry.startedAt,
                    endedAt = entry.endedAt,
                    kind = entry.kind,
                    summary = entry.summary,
                    commitCount = entry.commitCount,
                    isMerge = entry.isMerge,
                    saves = entry.saves.map { save -> HolderCardHistorySave(
                        oid = save.oid,
                        parentOids = save.parentOids,
                        authoredAt = save.authoredAt,
                        committedAt = save.committedAt,
                        message = save.message,
                        attribution = save.attribution,
                    ) },
                )
            },
            nextCursor = page.nextCursor,
            scanLimited = page.scanLimited,
        )
    }

    internal fun contributorsForSave(
        projectId: String,
        entry: HolderCardHistoryEntry,
        save: HolderCardHistorySave,
    ): List<HistoryContributor> = backgroundLane.call { historyContributors(it, projectId, entry, save) }

    /** Compares cardId's state at fromOid (null for a card's creation event, which has no
     * earlier version) against its state at toOid, both read directly from their commit trees.
     * toOid must be a real, previously-observed commit OID -- e.g. [HolderCardHistoryPage.headOid]
     * or an entry's lastOid -- never a live/moving "current" concept of the caller's own, so an
     * autosave landing between calls cannot silently change what is being compared. */
    fun compareCardHistory(
        projectId: String,
        cardId: String,
        fromOid: String?,
        toOid: String,
    ): HolderCardHistoryComparison {
        // Android compares from a given version, or shows the change a creation made.
        val mode = if (fromOid != null) CompareCardHistoryMode.SINCE else CompareCardHistoryMode.CHANGE
        val comparison = backgroundLane.call {
            History.compareCardHistory(it, projectId, cardId, toOid, fromOid, mode)
        }
        fun version(value: CardHistoryVersion) = HolderCardHistoryVersion(
            exists = value.exists, oid = value.oid, title = value.title, body = value.body,
        )
        return HolderCardHistoryComparison(
            // Android has always represented the absent state before creation with an empty OID.
            from = version(comparison.before).let { before ->
                if (fromOid == null && !before.exists) before.copy(oid = "") else before
            },
            to = version(comparison.after),
            summary = comparison.summary,
            lines = comparison.lines.map { line -> HolderCardHistoryDiffLine(
                origin = line.origin, text = line.text, oldLine = line.oldLine, newLine = line.newLine,
            ) },
            truncated = comparison.truncated,
            addedTags = comparison.addedTags,
            removedTags = comparison.removedTags,
        )
    }

    /** Restores cardId to the whole card snapshot recorded at historicalOid -- title, body,
     * links, milestones, hierarchy/location, tags, Resource references, and live/Trash state
     * together -- through the ordinary write path (a new "Restore card ..." commit). Never
     * checks out or rewrites Git history, so the pre-restore state remains its own, still-
     * reachable history entry. Returns what was restored: the card's ID, title and whether it is in the Trash. */
    fun restoreCardHistory(projectId: String, cardId: String, historicalOid: String): CardHistoryRestoreResult =
        saveLane.call { History.restoreCardHistorySnapshot(it, projectId, cardId, historicalOid) }

    /** cardId's explicit connections -- not inline [[wikilinks]] -- with its parent and live children,
     * which hierarchy shows automatically. Titles come from the linked cards and resources, as on
     * Desktop; a link whose card or resource cannot be read has no title. */
    fun listCardLinks(projectId: String, cardId: String): HolderCardLinks = readLane.call { context ->
        val titles = HashMap<String, String?>()
        fun cardTitle(id: String): String? = titles.getOrPut(id) {
            try {
                Cards.getCardMetadata(context, projectId, id).title
            } catch (_: NotFoundException) {
                null
            }
        }
        val resourceLabels by lazy { Resources.listResources(context, projectId).associate { it.resourceId to it.label } }
        val outgoing = Links.listCardLinks(context, projectId, cardId).map { link ->
            HolderOutgoingLink(
                toCardId = link.targetId,
                toType = link.targetType.value,
                kind = link.kind,
                label = link.label,
                toTitle = when (link.targetType) {
                    LinkTargetType.CARD -> cardTitle(link.targetId)
                    LinkTargetType.RESOURCE -> resourceLabels[link.targetId]
                    else -> null
                },
            )
        }
        val backlinks = Links.listCardBacklinks(context, projectId, cardId)
            .filter { it.sourceType == LinkSourceType.CARD }
            .map { link -> HolderBacklink(link.sourceId, link.kind, link.label, cardTitle(link.sourceId)) }
        val parent = Cards.getCardMetadata(context, projectId, cardId).parentCardId?.let { parentId ->
            cardTitle(parentId)?.let { title -> HolderCardRef(parentId, title) }
        }
        val children = Cards.listCards(context, projectId, parent = ListCardsParent.CardId(cardId),
                                       order = ListCardsOrder.SORT_KEY_ASC, limit = 5000)
            .items.map { child -> HolderCardRef(child.cardId, child.title) }
        HolderCardLinks(outgoing, backlinks, parent, children)
    }

    /** Adds (or updates, if fromCardId/toCardId/kind already matches) an explicit connection between
     * two cards in projectId. With [ifAbsent], one that already exists is left as it is, label and
     * all: for accepting a suggestion that may be out of date. */
    fun addCardLink(
        projectId: String,
        fromCardId: String,
        toCardId: String,
        kind: String,
        label: String? = null,
        ifAbsent: Boolean = false,
    ) {
        saveLane.call {
            Links.addCardLink(it, projectId, fromCardId,
                NewLink(targetType = NewLinkTargetType.CARD, targetId = toCardId, kind = kind, label = label, ifAbsent = ifAbsent.takeIf { it }))
        }
    }

    fun removeCardLink(projectId: String, fromCardId: String, toCardId: String, kind: String) {
        saveLane.call { Links.removeCardLink(it, projectId, fromCardId, RemoveCardLinkTargetType.CARD, toCardId, kind) }
    }

    /** Attach an existing resource to a live card in the same project. */
    fun attachResource(projectId: String, cardId: String, resourceId: String, label: String?) {
        saveLane.call {
            Links.addCardLink(it, projectId, cardId,
                NewLink(targetType = NewLinkTargetType.RESOURCE, targetId = resourceId, kind = ATTACHMENT, label = label))
        }
    }

    /** Remove only the attachment link; the resource and stored file remain available. */
    fun detachResource(projectId: String, cardId: String, resourceId: String) {
        saveLane.call {
            Links.removeCardLink(it, projectId, cardId, RemoveCardLinkTargetType.RESOURCE, resourceId, ATTACHMENT)
        }
    }

    private const val ATTACHMENT = "attachment"

    @Volatile
    private var linkKindCatalog: List<HolderLinkKind>? = null

    /** Holder's built-in vocabulary of link kinds with curated English labels, from the contract's
     * list_link_kinds. Fetched once and cached -- the same for every project and device. */
    fun listLinkKinds(): List<HolderLinkKind> {
        linkKindCatalog?.let { return it }
        val parsed = readLane.call { Links.listLinkKinds(it) }
            .map { HolderLinkKind(id = it.kind, forward = it.forwardLabel, reverse = it.reverseLabel) }
        linkKindCatalog = parsed
        return parsed
    }

    private const val CONFLICT_COPY_LINK_KIND = "conflict_copy_of"

    /** Resolves kind to a display label: the catalog's forward/reverse label if it's one of
     * Holder's built-in link kinds, otherwise a humanized (snake_case -> "Snake case") fallback
     * shown the same regardless of direction, since an arbitrary custom kind has no known
     * reverse. */
    fun linkKindLabel(kind: String, forward: Boolean): String {
        // Sync's own link from a conflict copy to its card. It isn't in the catalog, which also
        // lists the kinds a person can pick, and only sync may make it.
        if (kind == CONFLICT_COPY_LINK_KIND) return if (forward) "Conflict copy of" else "Has conflict copy"
        val entry = listLinkKinds().firstOrNull { it.id == kind }
        if (entry != null) return if (forward) entry.forward else entry.reverse
        return kind.replace('_', ' ').replaceFirstChar { it.uppercase() }
    }

    /** cardId's tags: those added with addCardTag, and those written in its text. */
    fun listCardTags(projectId: String, cardId: String): List<String> =
        readLane.call { Cards.getCard(it, projectId, cardId) }.tags

    /** Adds tag to cardId, normalized to lowercase, without changing its text. A card that already
     * carries the tag, added or written in its text, is left as it is. */
    fun addCardTag(projectId: String, cardId: String, tag: String) {
        saveLane.call { Cards.addCardTag(it, projectId, cardId, tag) }
    }

    enum class RemoveTagResult { REMOVED, WRITTEN_IN_TEXT }

    /** Removes tag from cardId, normalized to lowercase. A card that does not carry it is left as
     * it is. WRITTEN_IN_TEXT means the card stays tagged, since its text is never rewritten: the
     * caller should point the user at the text itself. */
    fun removeCardTag(projectId: String, cardId: String, tag: String): RemoveTagResult = try {
        saveLane.call { Cards.removeCardTag(it, projectId, cardId, tag) }
        RemoveTagResult.REMOVED
    } catch (_: ConflictException) {
        RemoveTagResult.WRITTEN_IN_TEXT
    }

    /** cardId's tags, and those of them removeCardTag would take off: the ones not written in its
     * text. Callers should offer removal only for [HolderCardTags.removable]. */
    fun cardTags(projectId: String, cardId: String): HolderCardTags {
        val card = readLane.call { Cards.getCard(it, projectId, cardId) }
        return HolderCardTags(card.tags, card.removableTags)
    }

    /** Cards in projectId carrying tag (case-insensitive), newest update first, then descending card ID. */
    fun cardsWithTag(projectId: String, tag: String): List<HolderCardRef> = cardsWithTagPaged(projectId, tag, 5000)

    internal fun cardsWithTagPaged(projectId: String, tag: String, pageSize: Int): List<HolderCardRef> {
        val result = ArrayList<HolderCardRef>()
        readLane.call { context ->
            var cursor: String? = null
            do {
                val page = Cards.listCards(context, projectId, tag = tag, order = ListCardsOrder.UPDATED_DESC,
                                           limit = pageSize, cursor = cursor)
                result.ensureCapacity(result.size + page.items.size)
                page.items.forEach { card -> result.add(HolderCardRef(cardId = card.cardId, title = card.title)) }
                cursor = page.nextCursor
            } while (cursor != null)
        }
        return result
    }

    /** Every distinct tag in projectId with how many cards carry it, most-used first. */
    fun listProjectTags(projectId: String): List<HolderTagCount> {
        return readLane.call { Cards.listProjectTags(it, projectId) }
            .map { HolderTagCount(tag = it.tag, count = it.cardCount) }
    }

    // A milestone's dates are roles with a calendar day or an instant. Android, like Desktop, shows
    // one with a single start and at most one end: an all-day milestone when its start is a day.
    // Android's screens hold a day as the epoch of its midnight UTC, and an instant as an epoch
    // written with this device's offset.
    private const val START = "start"
    private const val END = "end"
    private val INSTANT_FORMAT: DateTimeFormatter = DateTimeFormatter.ofPattern("yyyy-MM-dd'T'HH:mm:ssXXX")

    // HolderMilestone holds an all-day date as UTC midnight; these convert between the two.
    private fun dayOf(epoch: Long): String = Instant.ofEpochSecond(epoch).atOffset(ZoneOffset.UTC).toLocalDate().toString()

    private fun milestoneDate(role: String, epoch: Long, allDay: Boolean) = if (allDay) {
        MilestoneDate(role = role, date = dayOf(epoch))
    } else {
        MilestoneDate(role = role, datetime = Instant.ofEpochSecond(epoch).atZone(ZoneId.systemDefault()).format(INSTANT_FORMAT))
    }

    private fun epochOf(date: MilestoneDate): Long = date.date?.let { LocalDate.parse(it).atStartOfDay(ZoneOffset.UTC).toEpochSecond() }
        ?: OffsetDateTime.parse(requireNotNull(date.datetime)).toEpochSecond()

    /** The date a milestone is shown by, and its end when it has one Android can show. */
    private class ShownDates(val date: MilestoneDate, val end: MilestoneDate?, val hasSpan: Boolean)

    /** Its single start, with its end if it has at most one. Otherwise, as with a milestone made
     * elsewhere with only a due date, the earliest date whose role it holds once. Null only when
     * every role repeats, which only hand-editing makes. */
    private fun shownDates(dates: List<MilestoneDate>): ShownDates? {
        val counts = dates.groupingBy { it.role }.eachCount()
        dates.singleOrNull { it.role == START }?.let { start ->
            val single = (counts[END] ?: 0) <= 1
            return ShownDates(start, if (single) dates.singleOrNull { it.role == END } else null, single)
        }
        val date = dates.filter { counts[it.role] == 1 }.minByOrNull(::epochOf) ?: return null
        return ShownDates(date, null, hasSpan = false)
    }

    /** A milestone as Android shows it (see shownDates), or null when it has no date to show by. */
    private fun holderMilestone(
        milestoneId: String, cardId: String, dates: List<MilestoneDate>, kind: String?, description: String?,
        createdAt: Long, updatedAt: Long, cardTitle: String? = null,
    ): HolderMilestone? {
        val shown = shownDates(dates) ?: return null
        return HolderMilestone(milestoneId, cardId, epochOf(shown.date), shown.end?.let(::epochOf),
                               shown.date.date != null, kind, description, createdAt, updatedAt, cardTitle,
                               role = shown.date.role, hasSpan = shown.hasSpan)
    }

    private fun holderMilestone(m: Milestone) =
        holderMilestone(m.milestoneId, m.cardId, m.dates, m.kind, m.description, m.createdAt, m.updatedAt)

    /** The dates for a start and an optional end, with the milestone's other dates kept in place. */
    private fun withStartAndEnd(kept: List<MilestoneDate>, startAt: Long, endAt: Long?, allDay: Boolean) =
        listOfNotNull(milestoneDate(START, startAt, allDay), endAt?.let { milestoneDate(END, it, allDay) }) +
            kept.filter { it.role != START && it.role != END }

    /** cardId's milestones, ordered by start (soonest first). */
    fun listCardMilestones(projectId: String, cardId: String): List<HolderMilestone> =
        readLane.call { Milestones.listCardMilestones(it, projectId, cardId) }
            .mapNotNull(::holderMilestone).sortedBy { it.startAt }

    /** Adds a milestone to cardId: a point in time when endAt is null, otherwise a span. */
    fun addCardMilestone(
        projectId: String,
        cardId: String,
        startAt: Long,
        endAt: Long? = null,
        allDay: Boolean = false,
        kind: String? = null,
        description: String? = null,
    ): HolderMilestone {
        val milestone = NewMilestone(dates = withStartAndEnd(emptyList(), startAt, endAt, allDay),
                                     kind = kind, description = description)
        return requireNotNull(holderMilestone(saveLane.call { Milestones.addCardMilestone(it, projectId, cardId, milestone) }))
    }

    /** Partially updates cardId's milestoneId. Each parameter left at its default (Unset) means
     * "leave unchanged"; pass Clear to null a clearable field (endAt/kind/description), or a real
     * value to set it. Changing its start, end or all-day keeps the milestone's other dates. For one
     * without a span (see HolderMilestone.hasSpan), startAt and allDay change its shown date in
     * place, keeping that date's role, and endAt can only be left alone or cleared (a no-op). */
    fun updateCardMilestone(
        projectId: String,
        cardId: String,
        milestoneId: String,
        startAt: Long? = null,
        endAt: OptionalLong = OptionalLong.Unset,
        allDay: Boolean? = null,
        kind: OptionalString = OptionalString.Unset,
        description: OptionalString = OptionalString.Unset,
    ): HolderMilestone = saveLane.call { context ->
        val dates = if (startAt == null && endAt is OptionalLong.Unset && allDay == null) null else {
            val current = Milestones.listCardMilestones(context, projectId, cardId).single { it.milestoneId == milestoneId }
            val shown = requireNotNull(holderMilestone(current)) { "the milestone has no date to change" }
            if (shown.hasSpan) {
                val end = when (endAt) {
                    is OptionalLong.Unset -> shown.endAt
                    is OptionalLong.Clear -> null
                    is OptionalLong.Value -> endAt.value
                }
                withStartAndEnd(current.dates, startAt ?: shown.startAt, end, allDay ?: shown.allDay)
            } else {
                // Change the shown date in place, keeping its role and every other date.
                require(endAt !is OptionalLong.Value) { "this milestone has no end to change" }
                val date = milestoneDate(shown.role, startAt ?: shown.startAt, allDay ?: shown.allDay)
                current.dates.map { if (it.role == shown.role) date else it }
            }
        }
        fun change(value: OptionalString): Change<String> = when (value) {
            is OptionalString.Unset -> Change.Keep
            is OptionalString.Clear -> Change.Clear
            is OptionalString.Value -> Change.Set(value.value)
        }
        val update = MilestoneUpdate(dates = dates, kind = change(kind), description = change(description))
        requireNotNull(holderMilestone(Milestones.updateCardMilestone(context, projectId, cardId, milestoneId, update)))
    }

    /** A no-op, not an error, if milestoneId doesn't exist or belongs to a different card. */
    fun removeCardMilestone(projectId: String, cardId: String, milestoneId: String) {
        try {
            saveLane.call { Milestones.removeCardMilestone(it, projectId, cardId, milestoneId) }
        } catch (_: NotFoundException) {
        }
    }

    /** The live cards made and last changed on the device-local days [firstDay] to [lastDay], from
     * core's calendar: only those cards, not the project's (issue #720). */
    fun calendarCards(projectId: String, firstDay: LocalDate, lastDay: LocalDate): HolderCalendarCards {
        val zone = ZoneId.systemDefault()
        val calendar = readLane.call {
            Milestones.getCalendar(it, projectId, firstDay.toString(), lastDay.toString(), zone.id)
        }
        return HolderCalendarCards(
            created = calendar.createdCards.map(::fromContractMetadata),
            updated = calendar.updatedCards.map(::fromContractMetadata),
        )
    }

    /** Every milestone in projectId with a date in the device-local days from [from] to [to], ordered
     * by start -- the Calendar's primary query. Core decides what is in the window: a day milestone by
     * its days, a timed one by its instants in this zone. Never includes a trashed card's milestones. */
    fun listMilestonesInRange(projectId: String, from: Long, to: Long): List<HolderMilestone> {
        val zone = ZoneId.systemDefault()
        val firstDay = Instant.ofEpochSecond(from).atZone(zone).toLocalDate().toString()
        val lastDay = Instant.ofEpochSecond(to).atZone(zone).toLocalDate().toString()
        // Milestones only: over a window of years, the cards made and changed would be nearly all.
        return readLane.call { Milestones.getCalendar(it, projectId, firstDay, lastDay, zone.id, includeCards = false) }.milestones
            .mapNotNull { m ->
                holderMilestone(m.milestoneId, m.cardId, m.dates, m.kind, m.description, m.createdAt, m.updatedAt, m.cardTitle)
            }
            .sortedBy { it.startAt }
    }

    /** [terms]' counts across [projectId]'s live cards (see get_term_statistics), by
     * tokenize's stems forms in [language]. Counting writes derived rows on the derived lane, in
     * reads of up to [TERM_READ_BUDGET_MS] each, and gives way whenever the save lane is busy.
     * Each read counts for no longer than the patience left when it starts, so it stops after
     * [patienceMs] with the last result, which says whether it is complete; with no patience,
     * after one short read. */
    fun termStatistics(
        projectId: String,
        language: String?,
        terms: List<String>,
        patienceMs: Long = TERM_PATIENCE_MS,
    ): TermStatistics = inShortReads(patienceMs, { it.complete }) { handle, budgetMs ->
        Search.getTermStatistics(handle, TermStatisticsRequest(projectId, language, terms, budgetMs))
    }

    /** The phrases that best say what [cardId] is about among [projectId]'s cards (see
     * get_card_keyphrases), ranked on the derived lane, so neither saves nor reads wait for it.
     * Ranking writes nothing with a zero budget: once to check the request and, when the
     * project's counts are up to date, to answer it; otherwise the counts catch up as
     * [termStatistics] does, as far as [patienceMs] allows, and the card is ranked again. */
    fun cardKeyphrases(
        projectId: String,
        cardId: String,
        language: String?,
        limit: Int = 10,
        patienceMs: Long = TERM_PATIENCE_MS,
    ): CardKeyphrases {
        val request = CardKeyphrasesRequest(projectId, cardId, language, limit, budgetMs = 0)
        val first = derivedLane.callWithoutChange { Search.getCardKeyphrases(it, request) }
        if (first.complete) return first
        termStatistics(projectId, language, emptyList(), patienceMs)
        return derivedLane.callWithoutChange { Search.getCardKeyphrases(it, request) }
    }

    /** Tags and links to suggest for [cardId] from [projectId]'s own tags and titles (see
     * suggest_card_connections), on the derived lane. As [cardKeyphrases]: matched first without
     * counting; when the counts are behind or matching gave way to a save, the counts catch up as
     * [termStatistics] does and the card is matched again, all within [patienceMs]. */
    fun cardConnections(
        projectId: String,
        cardId: String,
        language: String?,
        limit: Int = 10,
        patienceMs: Long = TERM_PATIENCE_MS,
    ): CardConnections {
        val request = CardConnectionsRequest(projectId, cardId, language, limit, budgetMs = 0)
        val until = System.nanoTime() + patienceMs * 1_000_000
        fun leftMs() = ((until - System.nanoTime()) / 1_000_000).coerceAtLeast(0)
        val first = derivedLane.callWithoutChange { Search.suggestCardConnections(it, request) }
        if (first.complete) return first
        if (leftMs() > 0) termStatistics(projectId, language, emptyList(), leftMs())
        // Matching may have given way to a save rather than the counts being behind; out of
        // patience, or with the save lane still busy, the first answer stands.
        if (leftMs() == 0L || !saveLane.awaitIdle(leftMs())) return first
        return derivedLane.callWithoutChange { Search.suggestCardConnections(it, request) }
    }

    /** Repeats [read] on the derived lane, each its own call, until [done] or [patienceMs] pass.
     * A read that stopped early may have given way to a save: the next waits until the save
     * lane is idle, so the save goes first. Derived rows only, so no call counts as a change
     * for sync. */
    private fun <T> inShortReads(patienceMs: Long, done: (T) -> Boolean, read: (Long, Int) -> T): T {
        val until = System.nanoTime() + patienceMs * 1_000_000
        while (true) {
            // The budget as the read starts, after any wait for the lane.
            val result = derivedLane.callWithoutChange { handle ->
                read(handle, termReadBudgetMs((until - System.nanoTime()) / 1_000_000))
            }
            if (done(result)) return result
            val leftMs = (until - System.nanoTime()) / 1_000_000
            if (leftMs <= 0 || !saveLane.awaitIdle(leftMs)) return result
            if (Thread.currentThread().isInterrupted) throw InterruptedException()
        }
    }

    fun searchCards(projectId: String, query: String, limit: Int = 50, includeAttachments: Boolean = false): List<HolderSearchResult> =
        readLane.call { handle ->
            val cards = Search.searchCards(handle, projectId, query, limit)
                .map { HolderSearchResult(it.cardId, it.title, it.snippet) }
            if (!includeAttachments || cards.size == limit) return@call cards
            val attachments = try {
                Search.searchAttachmentCards(handle, projectId, query, limit)
            } catch (_: InvalidArgumentException) {
                // Card-specific FTS column filters such as title: have no page equivalent.
                emptyList()
            }
            (cards + attachments.map { HolderSearchResult(it.cardId, it.title, "Attachment · ${it.snippet}") })
                .distinctBy { it.cardId }.take(limit)
        }

    /** Searches indexed titles for a phrase, with an exact fallback for titles such as emoji. */
    fun searchCardTitles(projectId: String, query: String, limit: Int, offset: Int): List<HolderCardRef> {
        val phrase = query.replace("\"", "\"\"")
        return readLane.call { context ->
            val matches = Search.searchCards(context, projectId, "title : \"$phrase\"*", limit, offset)
            if (matches.isEmpty()) {
                Search.searchCardsByExactTitle(context, projectId, query, limit, offset)
                    .map { HolderCardRef(it.cardId, it.title) }
            } else {
                matches.map { HolderCardRef(it.cardId, it.title) }
            }
        }
    }

    /** remoteUrl null or empty, as from an emptied remote field, clears the configured remote. */
    fun updateProjectGitRemote(projectId: String, remoteUrl: String?): HolderProject =
        fromContractProject(saveLane.call {
            val change = if (remoteUrl.isNullOrEmpty()) Change.Clear else Change.Set(remoteUrl)
            Projects.updateProject(it, projectId, ProjectUpdate(gitRemoteUrl = change))
        })

    /** The devices recorded in [projectId], oldest first. */
    fun listProjectDevices(projectId: String): List<ProjectDevice> =
        saveLane.callWithoutChange { Projects.listProjectDevices(it, projectId) }

    /** Removes the record of the device with [deployKeyId] from [projectId] and commits that. */
    fun removeProjectDevice(projectId: String, deployKeyId: Long) {
        saveLane.call { Projects.removeProjectDevice(it, projectId, deployKeyId) }
    }

    /** Re-registers the background lane's native git signer with the key [projectId] uses at [remote], or
     * at its own address --
     * must only ever be called on the background lane, immediately before the one native call
     * it's preparing for, in the same lane call. The context holds one signer, not one per
     * project, so selecting and using it in one lane call is what stops another project's
     * sync from switching the key in between. Best-effort, matching [initialize]'s own policy: a
     * Keystore hiccup here shouldn't crash a sync, it should just fail that one push/pull with
     * whatever auth error the native side reports -- same failure shape as a real key mismatch
     * would produce. */
    private fun selectGitSignerForProject(contextHandle: Long, projectId: String, remote: String? = null) {
        val dir = dataDir ?: return
        runCatching {
            team.holder.android.git.GitIdentity.registerWithNative(
                contextHandle,
                dir,
                alias = team.holder.android.git.GitIdentity.aliasFor(
                    projectId,
                    remote ?: Projects.getProject(contextHandle, projectId).gitRemoteUrl,
                ),
            )
        }
    }

    fun testGitRemote(projectId: String, branch: String? = null): GitTestRemoteResult {
        val result = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            Git.testProjectRemote(it, projectId, RemoteTest())
        }
        return GitTestRemoteResult(
            status = result.status.value,
            remoteHasHead = result.remoteHasHead,
            errorMessage = if (result.status == RemoteTestResultStatus.REMOTE_UNSET) "Remote URL is not configured."
                else result.errorMessage,
            server = result.server,
        )
    }

    fun probeRemoteUrl(projectId: String, url: String): GitTestRemoteResult {
        val result = backgroundLane.call {
            selectGitSignerForProject(it, projectId, url)
            Git.testProjectRemote(it, projectId, RemoteTest(remoteUrl = url))
        }
        return GitTestRemoteResult(
            status = result.status.value,
            remoteHasHead = result.remoteHasHead,
            errorMessage = result.errorMessage,
            server = result.server,
        )
    }

    /** Trusts exactly this key for its server from now on, in place of any other. Only for when the
     * person has seen its fingerprint and said so. */
    fun trustGitServer(server: GitServerKey) {
        // On the background lane, where registerWithNative writes the same file.
        backgroundLane.call { team.holder.android.contract.Runtime.trustGitServer(server.host, server.port, server.key) }
    }

    /** Removes the lock files Git left in projectId, after a [RepositoryLockedException] and only when
     * the user asks for it. */
    fun clearGitLocks(projectId: String) {
        saveLane.call { Git.clearGitLocks(it, projectId) }
    }

    fun pushGit(projectId: String, branch: String? = null, setUpstream: Boolean = true): GitPushResult {
        val result = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            Git.pushProject(it, projectId, PushOptions(branch = branch, setUpstream = setUpstream)).push
        }
        return GitPushResult(
            status = result.status.value,
            aheadCount = result.aheadCount,
            behindCount = result.behindCount,
            errorMessage = result.errorMessage,
        )
    }

    fun pullGit(projectId: String): GitPullResult {
        val (pull, changed) = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            watchingHead(it, projectId, { Git.pullProject(it, projectId).pull }) { pull ->
                pull.status == team.holder.android.contract.PullPhaseStatus.SUCCEEDED
            }
        }
        if (changed) notifyProjectDataChanged(projectId)
        if (pull.conflictsResolved > 0) notifyConflictCopiesArrived(projectId, pull.conflictsResolved)
        return GitPullResult(
            // The old Android result reports an unset remote as a failed pull.
            status = if (pull.status == team.holder.android.contract.PullPhaseStatus.REMOTE_UNSET) "failed"
                else pull.status.value,
            errorMessage = pull.errorMessage,
            conflictsResolved = pull.conflictsResolved,
        )
    }

    /** Every conflict copy waiting for review in [projectId]: a card a pull kept both devices'
     * versions of, the other version saved as a "(conflicted copy)" card. */
    fun listConflictCopies(projectId: String): List<HolderConflictCopy> =
        readLane.call { Git.getProjectSyncState(it, projectId) }.conflictCopies.orEmpty()
            .filter { it.original != null && it.original.deletedAt == null && it.copyCard.deletedAt == null }
            .map { copy ->
                HolderConflictCopy(
                    projectId = projectId,
                    originalCardId = copy.originalCardId,
                    originalTitle = copy.original?.title.orEmpty(),
                    copyCardId = copy.copyCard.cardId,
                    copyTitle = copy.copyCard.title,
                )
            }

    /** [listConflictCopies] across every project, with each project's name. */
    fun listAllConflictCopies(): List<Pair<HolderProject, HolderConflictCopy>> =
        listProjects().flatMap { project ->
            runCatching { listConflictCopies(project.projectId) }.getOrDefault(emptyList()).map { project to it }
        }

    /** Both versions of a conflict copy pair, with the lines that differ. Changes nothing. */
    fun compareConflictCopy(projectId: String, copyId: String): ConflictComparison =
        readLane.call { Git.compareConflictCopy(it, projectId, copyId) }

    /**
     * Saves [title] and [content] to the original as the result of reviewing [copyId], then moves
     * the copy to Trash, carrying over everything that would otherwise only be on the copy: its
     * links, milestones and tags, its children (moved under the original) and links pointing at
     * it (pointed at the original). Nothing is lost, and the copy can be restored from Trash.
     *
     * When the copy can't go to Trash without moving the original (the original is filed under
     * it, say), or moving it fails, the copy is kept as an ordinary card instead, so the pair
     * still leaves review. Throws only when saving the result itself failed.
     */
    fun keepConflictResult(
        projectId: String,
        copyId: String,
        reviewToken: String,
        title: String,
        content: String,
    ): ConflictKeepOutcome = saveLane.call { context ->
        val saved = Git.resolveConflictCopy(context, projectId, copyId, ConflictResolution(reviewToken, title, content))
        val review = saved.cleanup
        val trashed = review.preservesOriginal && runCatching {
            Git.trashConflictCopy(
                context,
                projectId,
                copyId,
                TrashConflictCopyRequest(
                    cleanupToken = review.cleanupToken,
                    carryLinks = review.copyLinks.map { link ->
                        ConflictCopyLinkTarget(
                            targetProjectId = link.targetProjectId,
                            targetType = ConflictCopyLinkTargetTargetType.entries.single { it.value == link.targetType.value },
                            targetId = link.targetId,
                            kind = link.kind,
                        )
                    },
                    carryMilestones = review.copyMilestones.map { ConflictCopyMilestoneChoice(it.milestoneId) },
                    carryTags = review.copyTags.map { ConflictCopyTagChoice(it) },
                    adoptChildren = review.children.map { ConflictCopyChildChoice(it.cardId) },
                    retargetBacklinks = review.backlinks.map { ConflictCopyBacklinkSource(it.sourceProjectId, it.sourceId, it.kind) },
                ),
            )
        }.isSuccess
        if (trashed) return@call ConflictKeepOutcome.COPY_IN_TRASH
        // Saving changed the original, so the earlier review token no longer matches: compare
        // again for a fresh one, then let the copy go its own way.
        runCatching {
            val fresh = Git.compareConflictCopy(context, projectId, copyId)
            Git.separateConflictCopy(
                context, projectId, copyId,
                SeparateConflictCopyRequest(fresh.reviewToken, conflictCopyBaseTitle(fresh.copyCard.title)),
            )
        }.fold({ ConflictKeepOutcome.COPY_KEPT_SEPARATELY }, { ConflictKeepOutcome.COPY_STILL_TO_REVIEW })
    }

    /** Keeps both versions: the copy becomes an ordinary card called [title], no longer a
     * conflict copy. */
    fun keepBothConflictVersions(projectId: String, copyId: String, reviewToken: String, title: String) {
        saveLane.call { Git.separateConflictCopy(it, projectId, copyId, SeparateConflictCopyRequest(reviewToken, title)) }
    }

    fun gitSyncStatus(projectId: String): GitSyncStatus {
        val sync = readLane.call { Git.getProjectSyncState(it, projectId) }
        return GitSyncStatus(
            lastPushAt = sync.lastPushAt,
            lastPullAt = sync.lastPullAt,
            uncommittedChangesCount = sync.uncommittedChangesCount,
            unpushedCommitsCount = sync.unpushedCommitsCount,
            lastPushStatus = sync.lastPushStatus,
            lastPullStatus = sync.lastPullStatus,
            lastSyncError = sync.lastSyncError,
            conflictCopies = sync.conflictCopies.orEmpty(),
        )
    }

    /**
     * Pulls and/or pushes only if enough time has passed since the last attempt of each,
     * per the same cadence policy holder-daemon's background worker uses -- intended for a
     * periodic background job (see GitSyncWorker) to call on a tighter schedule than the
     * desired sync interval, without over-syncing. A no-op if the project has no remote
     * configured, or if neither is due yet. intervalSeconds <= 0 uses the built-in default
     * (1200s push / 300s pull).
     */
    fun gitSyncIfDue(
        projectId: String,
        pushIntervalSeconds: Int = 0,
        pullIntervalSeconds: Int = 0,
    ): GitSyncIfDueResult {
        val (result, changed) = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            watchingHead(it, projectId, {
                Git.syncProjectIfDue(it, projectId, maxOf(pushIntervalSeconds, 0), maxOf(pullIntervalSeconds, 0))
            }) { sync -> sync.pull.attempted && sync.pull.status == team.holder.android.contract.PullPhaseStatus.SUCCEEDED }
        }
        if (changed) notifyProjectDataChanged(projectId)
        if (result.pull.conflictsResolved > 0) notifyConflictCopiesArrived(projectId, result.pull.conflictsResolved)
        return GitSyncIfDueResult(
            pullAttempted = result.pull.attempted,
            pullStatus = attemptedStatus(result.pull),
            pullError = result.pull.errorMessage,
            pullConflictsResolved = result.pull.conflictsResolved,
            pushAttempted = result.push.attempted,
            pushStatus = attemptedStatus(result.push),
            pushError = result.push.errorMessage,
        )
    }

    /**
     * Runs pull-then-push as one serialized, forced operation -- unlike [gitSyncIfDue], not
     * gated by cadence. A failed pull always skips the push phase, so this is safe to call
     * as a single "Sync now" action rather than composing separate [pullGit]/[pushGit] calls
     * (which have no such ordering guarantee between them). A no-op if the project has no
     * remote configured.
     */
    fun gitSyncNow(
        projectId: String,
        branch: String? = null,
        setUpstream: Boolean = true,
    ): GitSyncNowResult {
        var changed = false
        val outcome = backgroundLane.call {
            selectGitSignerForProject(it, projectId)
            // The existing Android action leaves a project without a remote untouched.
            if (Projects.getProject(it, projectId).gitRemoteUrl.isNullOrEmpty()) {
                GitSyncNowResult(false, null, null, 0, false, null, null, 0, 0, null)
            } else {
                val options = PushOptions(branch = branch?.takeIf { value -> value.isNotEmpty() }, setUpstream = setUpstream)
                val (result, pulledChanges) = watchingHead(it, projectId, { Git.syncProject(it, projectId, options) }) { sync ->
                    sync.pull.attempted && sync.pull.status == team.holder.android.contract.PullPhaseStatus.SUCCEEDED
                }
                changed = pulledChanges
                GitSyncNowResult(
                    pullAttempted = result.pull.attempted,
                    pullStatus = attemptedStatus(result.pull),
                    pullError = result.pull.errorMessage,
                    pullConflictsResolved = result.pull.conflictsResolved,
                    pushAttempted = result.push.attempted,
                    pushStatus = attemptedStatus(result.push),
                    pushError = result.push.errorMessage,
                    pushAheadCount = result.push.aheadCount,
                    pushBehindCount = result.push.behindCount,
                    pushLocalHeadCommit = result.push.localHeadCommit,
                )
            }
        }
        if (changed) notifyProjectDataChanged(projectId)
        if (outcome.pullConflictsResolved > 0) notifyConflictCopiesArrived(projectId, outcome.pullConflictsResolved)
        return outcome
    }

    /** A sync phase's status, or null when the phase was not attempted, as Android reports it. */
    private fun attemptedStatus(phase: PullPhase): String? = if (phase.attempted) phase.status.value else null

    private fun attemptedStatus(phase: PushPhase): String? = if (phase.attempted) phase.status.value else null

    fun encryptionCheck(projectId: String): EncryptionCheckResult {
        val result = backgroundLane.call { Maintenance.checkProjectEncryption(it, projectId) }
        val check = result.check
        return EncryptionCheckResult(
            privacyMode = result.privacyMode.value,
            ok = check.ok,
            checkedFiles = check.checkedFiles,
            unsafeFiles = check.unsafeFiles,
            unsafePaths = check.unsafePaths,
            message = check.message,
        )
    }

    /** [purpose] says who the file is for: a Home's can only be made to recover it. */
    fun exportRecoveryToken(
        projectId: String,
        pin: String,
        purpose: RecoveryTokenExportRequestPurpose,
    ): RecoveryTokenExportResult {
        val result = backgroundLane.call {
            Recovery.exportProjectRecoveryToken(it, projectId, RecoveryTokenExportRequest(pin = pin, purpose = purpose))
        }
        return RecoveryTokenExportResult(
            projectId = result.projectId,
            keyId = result.keyId,
            recoveryToken = result.recoveryToken,
        )
    }

    /** Re-establishes projectId's key material from a recovery token; projectId must already
     * exist and match the token's own project id. See importRecoveryTokenGlobal for recovering
     * onto a device that doesn't have the project yet. */
    fun importRecoveryToken(projectId: String, pin: String, recoveryToken: String) {
        saveLane.call {
            Recovery.importProjectRecoveryToken(it, projectId, RecoveryTokenImportRequest(pin = pin, recoveryToken = recoveryToken))
        }
    }

    /** The device-setup path: recovers a project from just a PIN and a recovery token, creating
     * it first if this device has never seen it before, and pulling its remote if the token
     * includes one. On the background lane, as saves mustn't wait for the download. */
    fun importRecoveryTokenGlobal(pin: String, recoveryToken: String): RecoveryTokenImportGlobalResult {
        val result = backgroundLane.call {
            Recovery.importRecoveryTokenGlobal(it, RecoveryTokenImportRequest(pin = pin, recoveryToken = recoveryToken))
        }
        onLocalChange?.invoke() // It can commit the project's settings, which should sync too.
        return RecoveryTokenImportGlobalResult(
            projectId = result.projectId,
            projectCreated = result.projectCreated,
            remoteHintPresent = result.remoteHintPresent,
            remoteConfigured = result.remoteConfigured,
            remoteError = result.remoteError,
            pullStatus = result.pullStatus.value,
            pullError = result.pullError,
        )
    }

    /** Storage locations (e.g. a Google Drive folder) available to attach Resources into,
     * within projectId. */
    /** projectId's storage locations, most recently updated first. */
    fun listLocations(projectId: String): List<HolderLocation> =
        readLane.call { Locations.listStorageLocations(it, projectId) }.data.map { location ->
            HolderLocation(location.locationId, location.projectId, location.name, location.provider.value,
                           location.configuration, location.createdAt, location.updatedAt)
        }

    /** Creates or updates a storage location. locationId identifies which -- pass a fresh
     * uuid to create one. */
    fun createLocation(
        locationId: String,
        projectId: String,
        name: String,
        provider: String,
        configuration: Map<String, String>,
        now: Long,
    ): HolderLocation {
        val location = NewStorageLocation(
            locationId = locationId, projectId = projectId, name = name,
            provider = NewStorageLocationProvider.entries.single { it.value == provider },
            configuration = configuration, createdAt = now, updatedAt = now,
        )
        val created = saveLane.call { Locations.createStorageLocation(it, location) }
        return HolderLocation(created.locationId, created.projectId, created.name, created.provider.value,
                              created.configuration, created.createdAt, created.updatedAt)
    }

    fun getResource(projectId: String, resourceId: String): HolderResource =
        fromContractResource(readLane.call { Resources.getResource(it, projectId, resourceId) })

    fun listResources(projectId: String): List<HolderResource> =
        readLane.call { Resources.listResources(it, projectId) }.map(::fromContractResource)

    internal fun deferredPdfOcr(projectId: String, source: ExtractionSource): DeferredPdfOcr =
        documentLane.call { Extractions.getDeferredPdfOcr(it, projectId, source) }

    internal fun saveAutomaticExtraction(projectId: String, request: AutomaticExtraction) {
        val saved = backgroundLane.call { Extractions.saveAutomaticExtraction(it, projectId, request).saved }
        if (saved) {
            notifyProjectDataChanged(projectId)
            onLocalChange?.invoke()
        }
    }

    internal fun readAttachmentExtraction(projectId: String, asset: HolderAsset): Extraction? =
        documentLane.call { readSavedAttachmentExtraction(it, projectId, asset) }

    internal fun readPdfTranslations(projectId: String, asset: HolderAsset): List<Translation> =
        documentLane.call { readSavedPdfTranslations(it, projectId, asset) }

    internal fun listCardAttachments(projectId: String, cardId: String): List<AttachmentSummary> =
        documentLane.call { Extractions.listCardAttachments(it, projectId, cardId) }

    /** The extraction's current pages and the commit holding them, to translate and then save. */
    internal fun pinExtraction(projectId: String, extractionId: String): PinnedExtraction =
        documentLane.call { Extractions.pinExtraction(it, projectId, extractionId) }

    /**
     * The text to translate into [targetLanguage] automatically, or null when no automatic
     * translation is needed: one already covers this text, or the user deleted it.
     */
    internal fun pendingAutomaticTranslation(projectId: String, extractionId: String, targetLanguage: String): PinnedExtraction? =
        backgroundLane.call { Extractions.pendingAutomaticTranslation(it, projectId, extractionId, targetLanguage).pinned }

    /** Saves an automatic translation, or returns null when the text changed or one already covers it. */
    internal fun saveAutomaticTranslation(projectId: String, translation: NewTranslation): Translation? {
        val saved = backgroundLane.call { Extractions.saveAutomaticTranslation(it, projectId, translation).saved }
        if (saved != null) {
            notifyProjectDataChanged(projectId)
            onLocalChange?.invoke()
        }
        return saved
    }

    /** Saves a reviewed translation as a new project resource. */
    internal fun createTranslation(projectId: String, translation: NewTranslation): Translation {
        val saved = saveLane.call { Extractions.createTranslation(it, projectId, translation) }
        notifyProjectDataChanged(projectId)
        return saved
    }

    private fun fromContractResource(resource: Resource) =
            HolderResource(
                resourceId = resource.resourceId,
                projectId = resource.projectId,
                type = resource.type,
                label = resource.label,
                createdAt = resource.createdAt,
                updatedAt = resource.updatedAt,
                assets = resource.assets.map { asset -> HolderAsset(
                    assetId = asset.assetId,
                    resourceId = resource.resourceId,
                    originalFilename = asset.originalFilename,
                    mediaType = asset.mediaType,
                    byteSize = asset.byteSize,
                    plaintextSha256 = asset.plaintextSha256,
                    createdAt = asset.createdAt,
                    updatedAt = asset.updatedAt,
                    placements = asset.placements.map { placement -> HolderPlacement(
                        placementId = placement.placementId,
                        locationId = placement.locationId,
                        encoding = placement.encoding.value,
                        storedByteSize = placement.storedByteSize,
                        createdAt = placement.createdAt,
                    ) },
                ) },
            )

    /** Imports sourceFilePath into projectId's Resource/Asset model, stores it via
     * locationId's storage provider (see [team.holder.android.resource.AndroidStorageProvider]),
     * and attaches it to cardId -- both as a structural link and, separately, by inserting a
     * `![label](holder://resource/<id>)` reference into the card's body, the caller's job just
     * like it is for holder-desktop (see HolderMarkdownViewer). Deduplicates by content hash
     * within the project -- a second import of identical bytes reuses the existing Resource. */
    fun importAsset(projectId: String, cardId: String, locationId: String, sourceFilePath: String): HolderAssetImportResult {
        val result = uploadLane.call {
            Resources.importAssetFile(it, AssetImportRequest(projectId, cardId, locationId, sourceFilePath))
        }
        onLocalChange?.invoke()
        return HolderAssetImportResult(result.resourceId, result.assetId, result.duplicateReused, result.linkCreated)
    }

    /** Downloads assetId's placementId back down to destinationFilePath via that placement's
     * Location's storage provider, verified against the Asset's recorded size/hash; bytes that fail
     * the check throw DataCorruptedException and leave no file. */
    fun retrieveAsset(resourceId: String, assetId: String, placementId: String, destinationFilePath: String) {
        backgroundLane.call { Resources.retrieveAssetFile(it, resourceId, assetId, placementId, destinationFilePath) }
    }

    private fun fromContractMetadata(card: CardMetadata) = HolderCard(
        card.cardId, card.projectId, card.title, card.parentCardId,
        card.createdAt, card.updatedAt, card.sortKey, card.deletedAt,
    )

    private fun storedCard(card: Card) =
        StoredCard(card.cardId, CardText(card.title, card.content), card.revision, card.updatedAt, card.writtenByAi)

    private fun fromContractCard(card: Card) = HolderCard(
        card.cardId, card.projectId, card.title, card.parentCardId,
        card.createdAt, card.updatedAt, card.sortKey, card.deletedAt,
    )
}

/** One term-count read on the derived lane. Saves don't wait for it: counting stops after the
 * card it is on whenever one is waiting. So it can be long, and each read's setup, which grows
 * with the project, is paid rarely: with 50 ms, a 10,000-card project took 35 minutes on a
 * moto g6. */
private const val TERM_READ_BUDGET_MS = 1_000

/** A read too short to count is no read; one this long counts a few cards. */
private const val TERM_READ_MIN_MS = 50

/** The budget of a term-count read starting with [leftMs] of the caller's patience: what is left,
 * up to [TERM_READ_BUDGET_MS], and never less than [TERM_READ_MIN_MS], so a caller with no
 * patience still gets one short read. */
internal fun termReadBudgetMs(leftMs: Long): Int =
    leftMs.coerceIn(TERM_READ_MIN_MS.toLong(), TERM_READ_BUDGET_MS.toLong()).toInt()

/** How long [HolderNative.termStatistics] keeps counting before giving what it has. */
private const val TERM_PATIENCE_MS = 10_000L
