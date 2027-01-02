// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Restore keeps links to cards, resources and people in the snapshot, and explicit external card links. */
enum class RecoverySnapshotLinkTargetType(val value: String) {
    CARD("card"),
    AI_MESSAGE("ai_message"),
    AI_THREAD("ai_thread"),
    RESOURCE("resource"),
    IDENTITY("identity"),
}

/** How the copy's bytes are stored. */
enum class RecoverySnapshotPlacementEncoding(val value: String) {
    PLAIN("plain"),
    HOLDER_ASSET_V1("holder_asset_v1"),
}

/** Storage provider kind. */
enum class RecoverySnapshotLocationProvider(val value: String) {
    LOCAL_DIRECTORY("local_directory"),
    S3_COMPATIBLE("s3_compatible"),
    GOOGLE_DRIVE("google-drive"),
}

/** That project's privacy mode. */
enum class RecoverySnapshotCardPrivacyMode(val value: String) {
    ENCRYPTED_GIT("encrypted_git"),
    PLAIN("plain"),
}

/** Outcome of the attempted pull. */
enum class RecoveryTokenGlobalImportResultPullStatus(val value: String) {
    NOT_ATTEMPTED("not_attempted"),
    SUCCEEDED("succeeded"),
    FAILED("failed"),
}

/** The new project's privacy mode. */
enum class RecoverySnapshotRestorePrivacyMode(val value: String) {
    ENCRYPTED_GIT("encrypted_git"),
    PLAIN("plain"),
}

/** Its privacy mode. */
enum class BackupRestorePrivacyMode(val value: String) {
    ENCRYPTED_GIT("encrypted_git"),
    PLAIN("plain"),
}

/** Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its owner keeps, to open the project again on a device of their own. */
enum class RecoveryTokenExportRequestPurpose(val value: String) {
    SHARE("share"),
    RECOVER("recover"),
}

/** A card's link, as a snapshot holds it. */
data class RecoverySnapshotLink(
    /** Restore keeps links to cards, resources and people in the snapshot, and explicit external card links. */
    val targetType: RecoverySnapshotLinkTargetType,
    /** What the link points at, by its ID when the snapshot was read. */
    val targetId: String,
    /** For a card in another project, that project; restore keeps such a link as it is. */
    val targetProjectId: String? = null,
    /** What the link means. */
    val kind: String,
    /** The link's label; null when it has none. */
    val label: String? = null,
)

/** A card's milestone, as a snapshot holds it. */
data class RecoverySnapshotMilestone(
    /** The milestone's dates. */
    val dates: List<MilestoneDate>,
    /** What the milestone is; null when unset. */
    val kind: String? = null,
    /** More about the milestone; null when unset. */
    val description: String? = null,
    /** People with roles on this milestone. Restore remaps them with the project's other identity references. */
    val people: List<MilestonePerson>,
    /** The recorded outcome. Milestones from snapshots before version 4 are outstanding. */
    val resolution: MilestoneResolution,
)

/** Where a stored copy of an asset's bytes is, so a restored resource can still be read. */
data class RecoverySnapshotPlacement(
    /** The placement's ID when the snapshot was read; restore gives it a new one. */
    val placementId: String,
    /** The storage location holding the copy, one of the snapshot card's locations. */
    val locationId: String,
    /** The copy's key within its storage location. */
    val objectKey: String,
    /** How the copy's bytes are stored. */
    val encoding: RecoverySnapshotPlacementEncoding,
    /** The stored copy's size in bytes. */
    val storedByteSize: Long,
    /** The SHA-256 of the stored copy's bytes, as hex. */
    val storedSha256: String,
    /** When the copy was stored. */
    val createdAt: Long,
)

/** A file kept for a resource, as a snapshot holds it. */
data class RecoverySnapshotAsset(
    /** The asset's ID when the snapshot was read; restore gives it a new one. */
    val assetId: String,
    /** The file's name when it was imported. */
    val originalFilename: String,
    /** The file's media type. */
    val mediaType: String,
    /** The file's size in bytes. */
    val byteSize: Long,
    /** The SHA-256 of the file's bytes, as hex. */
    val plaintextSha256: String,
    /** Where stored copies of the file are. */
    val placements: List<RecoverySnapshotPlacement>,
    /** When the asset was imported. */
    val createdAt: Long,
    /** When the asset last changed. */
    val updatedAt: Long,
)

/** A resource a card links to, as a snapshot holds it. */
data class RecoverySnapshotResource(
    /** The resource's ID when the snapshot was read; restore gives it a new one and updates links and holder://resource/ references in content to it. */
    val resourceId: String,
    /** What kind of thing the resource is. */
    val type: String,
    /** The resource's label. */
    val label: String,
    /** The resource's metadata. */
    val metadata: Map<String, List<String>>,
    /** The files kept for the resource. */
    val assets: List<RecoverySnapshotAsset>,
    /** When the resource was made. */
    val createdAt: Long,
    /** When the resource last changed. */
    val updatedAt: Long,
)

/** A storage location a card's resources use, as a snapshot holds it: its portable declaration only. */
data class RecoverySnapshotLocation(
    /** The location's ID when the snapshot was read; restore gives it a new one. */
    val locationId: String,
    /** Display name. */
    val name: String,
    /** Storage provider kind. */
    val provider: RecoverySnapshotLocationProvider,
    /** Portable non-secret provider configuration. */
    val configuration: Map<String, String>,
    /** When the declaration was made. */
    val createdAt: Long,
    /** When the declaration last changed. */
    val updatedAt: Long,
)

/** A card, as a snapshot holds it. */
data class RecoverySnapshotCard(
    /** The card's ID when the snapshot was read. Restore gives every card a new ID and uses this one only to keep links and the card tree between the cards it restores. */
    val cardId: String,
    /** The project the card was read from. */
    val projectId: String,
    /** That project's name. */
    val projectName: String,
    /** That project's privacy mode. */
    val privacyMode: RecoverySnapshotCardPrivacyMode,
    /** The card's title. */
    val title: String,
    /** The card's body. */
    val content: String,
    /** The tags kept with the card, normalized. Tags written in its content are not listed. */
    val tags: List<String>,
    /** What kind of card this is, such as ai or thread; null for a plain card. Snapshots before version 5 hold only plain cards. */
    val cardType: String? = null,
    /** What an AI card was asked and how that ended; null for other cards. */
    val prompted: CardPrompt? = null,
    /** The card's parent; null for a root card. Restore keeps a parent it also restores, and otherwise makes the card a root. */
    val parentCardId: String? = null,
    /** The card's place among its siblings; lower comes first. */
    val sortKey: Double,
    /** When the card was created. */
    val createdAt: Long,
    /** When the card was last changed. */
    val updatedAt: Long,
    /** The card's outgoing links. */
    val links: List<RecoverySnapshotLink>,
    /** The card's milestones. */
    val milestones: List<RecoverySnapshotMilestone>,
    /** The resources the card links to. */
    val resources: List<RecoverySnapshotResource>,
    /** The storage locations those resources' assets are placed in. */
    val locations: List<RecoverySnapshotLocation>,
    /** Whether the saved title and body are credited to an assistant. */
    val writtenByAi: Boolean,
)

/** One page of a project's recovery snapshot. */
data class RecoverySnapshotPage(
    /** Card previews in this page, most recently updated first. A page may contain only people or claims. */
    val cards: List<RecoverySnapshotCard>,
    /** All records in Core's encoding. Store every line, including those without a card preview. */
    val lines: List<String>,
    /** Pass back to read the next page; null on the last page. */
    val nextCursor: String? = null,
    /** The project's last commit when this page was read. Everything on this page and the ones before it is in its history. Null if something wasn't committed. */
    val commit: String? = null,
    /** The last commit of the project that its remote had too, when this page was read. Null if it never synced. */
    val syncedCommit: String? = null,
)

/** What restoring a backup did. */
data class RestoredBackup(
    /** Where the backup's cards are. */
    val project: Project,
    /** How many cards were added. Zero if everything in the backup was here. */
    val addedCards: Int,
    /** How many of the backup's cards are in the Trash here, where they stay. */
    val cardsInTrash: Int,
)

/** A password Core made up. */
data class GeneratedPassword(
    /** Six ordinary words in lower case, with a space between each. Nothing keeps a copy, so show it to the user. */
    val password: String,
)

/** A portable encrypted project key. */
data class ProjectRecoveryTokenExportResult(
    /** The project whose key was exported. */
    val projectId: String,
    /** The encrypted project's key ID; empty for a plain project. */
    val keyId: String,
    /** A Holder Message (.holder) of type recovery.key. */
    val recoveryToken: String,
)

/** The project whose key was restored. */
data class ProjectRecoveryTokenImportResult(
    /** The project whose key was restored. */
    val projectId: String,
)

/** The result of restoring a token to this device. */
data class RecoveryTokenGlobalImportResult(
    /** The project whose key was restored. */
    val projectId: String,
    /** Whether this device made the project from the token. */
    val projectCreated: Boolean,
    /** Whether the token names a Git remote. */
    val remoteHintPresent: Boolean,
    /** Whether that remote was configured. */
    val remoteConfigured: Boolean,
    /** Why remote configuration failed, or null. */
    val remoteError: String? = null,
    /** Outcome of the attempted pull. */
    val pullStatus: RecoveryTokenGlobalImportResultPullStatus,
    /** Why pulling failed, or null. */
    val pullError: String? = null,
)

/** A snapshot to restore into a new project. */
data class RecoverySnapshotRestore(
    /** The new project's name. */
    val projectName: String,
    /** The new project's privacy mode. */
    val privacyMode: RecoverySnapshotRestorePrivacyMode,
    /** All lines from read_recovery_snapshot, separated by newlines. */
    val snapshot: String,
    /** The message of the commit that adds the restored cards. */
    val commitMessage: String,
)

/** A device's backup of one project, to bring back. */
data class BackupRestore(
    /** The project's name when the backup was made. */
    val projectName: String,
    /** Its privacy mode. */
    val privacyMode: BackupRestorePrivacyMode,
    /** Whether it was that device's Home. */
    val isHome: Boolean,
    /** All lines from read_recovery_snapshot, separated by newlines. It may have been cut short. */
    val snapshot: String,
    /** The commit of the last page in the backup. */
    val commit: String? = null,
    /** The synced_commit of the first page in the backup. */
    val syncedCommit: String? = null,
    /** The message of the commit that adds the restored cards. */
    val commitMessage: String,
)

/** Password for the file, and who the file is for. */
data class RecoveryTokenExportRequest(
    /** Password that will open the file, as typed: Core ignores spaces, invisible characters and the case of A to Z. At least 12 characters without those. Ignored, and may be empty, for a plain project, whose file holds no key. */
    val pin: String,
    /** Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its owner keeps, to open the project again on a device of their own. */
    val purpose: RecoveryTokenExportRequestPurpose = RecoveryTokenExportRequestPurpose.SHARE,
)

/** Password and recovery key message to restore. */
data class RecoveryTokenImportRequest(
    /** Password the file was made with, as typed; Core ignores the same differences as when exporting. Ignored, and may be empty, for a plain project, whose file holds no key. */
    val pin: String,
    /** A Holder Message (.holder) of type recovery.key. */
    val recoveryToken: String,
)

/** The recovery token was made by an older or newer Holder. The message says which, and what to do, for the user. */
class RecoveryTokenFromAnotherVersionException(message: String) : ContractException(4003, message)

/** The recovery token or its password is invalid, or the token belongs to another project. */
class RecoveryTokenInvalidException(message: String) : ContractException(4001, message)

/** The recovery operations of core's C API. Each fails with a [ContractException]. */
object Recovery {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Read up to limit records of a project's recovery snapshot.
     * Store every line until next_cursor is null. People and claims have their own lines without
     * card previews. The daemon serves the complete snapshot separately.
     *
     * The project can change between two pages. For the whole snapshot, use the last page's commit and the first
     * page's synced_commit.
     */
    external fun readRecoverySnapshot(
        contextHandle: Long,
        projectId: String,
        cursor: String? = null,
        limit: Int = 500,
    ): RecoverySnapshotPage

    /**
     * Make a new project from a recovery snapshot's lines and commit the restored cards to it.
     * Cards, resources, assets, placements, locations, people and claims get new IDs. Links, evidence,
     * milestone roles, relationships, holder://resource/ references and the card tree follow them.
     * Supply lines of one version (1, 2 or 3) in any order. Claims and roles can outlive their
     * targets. Each absent target gets one fresh ID without creating a record. Invalid records
     * or missing required storage locations leave no project.
     * The daemon does not serve this.
     */
    external fun restoreRecoverySnapshot(
        contextHandle: Long,
        request: RecoverySnapshotRestore,
    ): Project

    /**
     * Bring back a project from a device's backup, as that device had it.
     * The project and its cards, resources, people and claims keep their IDs, unless something else here
     * has one of them. The cards of a Home go into this device's Home. Restoring a backup again only
     * adds cards that are no longer here, not even in the Trash.
     *
     * A project that is here already is never changed. If its history has the backup's commit, it has had
     * everything in the backup, so nothing is added. Otherwise, the cards that don't read the same
     * there go into a new project. Nothing is decided by dates.
     * The daemon does not serve this.
     */
    external fun restoreBackup(
        contextHandle: Long,
        request: BackupRestore,
    ): RestoredBackup

    /**
     * Restore a plain project with verified local copies of its assets.
     * The caller extracts each plaintext payload as a file named by its SHA-256 in
     * asset_directory. Core checks the bytes, copies them into the private workspace,
     * and replaces source placements with local ones. A failed restore leaves no project.
     */
    external fun restoreRecoveryBundle(
        contextHandle: Long,
        request: RecoverySnapshotRestore,
        assetDirectory: String,
    ): Project

    /**
     * Restore a local recovery JSON Lines file into a new unencrypted project.
     * Uses the same ID remapping as restore_recovery_snapshot. The caller keeps the
     * file unchanged for the duration of the call and owns its cleanup. Supply an
     * asset directory with SHA-256-named plaintext files to verify and restore
     * local copies of the assets in a private workspace.
     */
    external fun restoreRecoverySnapshotFile(
        contextHandle: Long,
        snapshotPath: String,
        projectName: String,
        assetDirectory: String? = null,
    ): Project

    /**
     * Make up a password for a recovery file or an invitation.
     * Six words chosen at random, which is too many to guess and few enough to write down. Each call
     * gives another. It is not logged or stored.
     */
    external fun generatePassword(): GeneratedPassword

    /**
     * Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote travels
     * without any user or password in it.
     * A plain project's token holds no key and needs no password: it names the project and its Git remote, so another
     * device with access to that remote can add the project. A plain project without a remote is InvalidArgument, as
     * is an encrypted project with a password under 12 characters. A Home can only be exported to
     * recover it: otherwise it is a Conflict.
     */
    external fun exportProjectRecoveryToken(
        contextHandle: Long,
        projectId: String,
        request: RecoveryTokenExportRequest,
    ): ProjectRecoveryTokenExportResult

    /**
     * Restore an encrypted project's key from a token for that project. A plain project's token holds no key, so
     * it's RecoveryTokenInvalid.
     */
    external fun importProjectRecoveryToken(
        contextHandle: Long,
        projectId: String,
        request: RecoveryTokenImportRequest,
    ): ProjectRecoveryTokenImportResult

    /**
     * Restore a token, finding its project here or making one from the token's metadata.
     * If the token names a Git remote, configure it and attempt a pull. A project this device already has keeps its
     * own remote: the token's only fills in a missing one. Remote and pull failures
     * are reported in the result. Returns 201 when the project was created, otherwise 200. A plain project's token
     * needs no password; one for a project this device holds in the other privacy mode is RecoveryTokenInvalid. A project
     * removed from this device while the import waited is NotFound.
     */
    external fun importRecoveryTokenGlobal(
        contextHandle: Long,
        request: RecoveryTokenImportRequest,
    ): RecoveryTokenGlobalImportResult
}
