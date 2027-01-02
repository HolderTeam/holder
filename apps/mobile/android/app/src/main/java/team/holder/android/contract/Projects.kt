// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/**
 * The name of the project Holder makes on a device that has none. It can't be renamed, but another
 * project can be called the same: is_home says which one it is.
 */
const val HOME_PROJECT_NAME = "Home"

/** What to tell someone who tries to share a Home. */
const val HOME_IS_PRIVATE = "Home is private to you, so it can't be shared. To share cards, make a project for them."

/** The content of Home's welcome card. Its first line, without the heading's hashes, is the card's title. */
const val WELCOME_CARD = "# Welcome to Holder\n\nClick here to edit your first card (tap if you are using a touchscreen).\n\nThe first line is the card’s title. By Markdown convention, we declare the title with a hash (#), but you don't have to.\n\nTry changing the title above.\n\nTwo square brackets create an internal link: [[MySecondCard]]\n\nFollow the link to it. Since it doesn’t exist yet, you’ll be prompted to create it.\n\nCreate more cards whenever you like, or simply by making internal links.\n\nExplore the other tools when you’re ready, this is enough to get started.\n\nHappy card writing!\n"

enum class ListProjectsOrder(val value: String) {
    UPDATED_AT_DESC("updated_at_desc"),
    UPDATED_AT_ASC("updated_at_asc"),
    CREATED_AT_DESC("created_at_desc"),
    CREATED_AT_ASC("created_at_asc"),
    NAME_DESC("name_desc"),
    NAME_ASC("name_asc"),
}

/** How the project's files are stored. */
enum class ProjectPrivacyMode(val value: String) {
    ENCRYPTED_GIT("encrypted_git"),
    PLAIN("plain"),
}

/** Why its cards aren't here. removed_here: it was taken off this device. never_synced: only the device that made it has its cards, and that device has to sync it first. not_fetched: it is among this device's projects, but its first sync hasn't worked yet. cannot_open: Home lists it, but this device couldn't open it. */
enum class MissingProjectReason(val value: String) {
    REMOVED_HERE("removed_here"),
    NEVER_SYNCED("never_synced"),
    NOT_FETCHED("not_fetched"),
    CANNOT_OPEN("cannot_open"),
}

/** How the project's files are stored. */
enum class NewProjectPrivacyMode(val value: String) {
    ENCRYPTED_GIT("encrypted_git"),
    PLAIN("plain"),
}

/** How to generate the project's ID and new card IDs. UUIDv7 IDs sort by creation time. Choose UUIDv4 for randomly ordered IDs that contain no timestamp. An explicitly supplied project ID stays as given. */
enum class NewProjectIdScheme(val value: String) {
    UUID7("uuid7"),
    UUID4("uuid4"),
}

/** A project on this device. */
data class Project(
    /** The project's ID. */
    val projectId: String,
    /** The project's name. */
    val name: String,
    /** The directory that holds the project's repository on this device. */
    val rootPath: String,
    /** The Git remote the project syncs with; null when it has none. */
    val gitRemoteUrl: String? = null,
    /** Who hosts the Git remote, such as github; null when unknown. */
    val gitProvider: String? = null,
    /** How the project's files are stored. */
    val privacyMode: ProjectPrivacyMode,
    /** The ID of an encrypted project's key; null for a plain project. */
    val projectKeyId: String? = null,
    /** When the project was made. */
    val createdAt: Long,
    /** When the project's settings last changed. */
    val updatedAt: Long,
    /** Whether this is this device's Home: the project that is private to one person. Its name doesn't decide it. A device may have none. */
    val isHome: Boolean,
    /** False for a Home, this device's or one that another device made: every way of sharing it is refused. */
    val canBeShared: Boolean,
)

/** What ensure_home_project did. */
data class HomeProject(
    /** The Home project it made; null when the device already had a project, which it left alone. */
    val project: Project? = null,
)

/** A project in a listing. */
data class ProjectListItem(
    /** The project's ID. */
    val projectId: String,
    /** The project's name. */
    val name: String,
    /** The directory that holds the project's repository on this device. */
    val rootPath: String,
    /** The Git remote the project syncs with; null when it has none. */
    val gitRemoteUrl: String? = null,
    /** Who hosts the Git remote, such as github; null when unknown. */
    val gitProvider: String? = null,
    /** How the project's files are stored. */
    val privacyMode: ProjectPrivacyMode,
    /** The ID of an encrypted project's key; null for a plain project. */
    val projectKeyId: String? = null,
    /** When the project was made. */
    val createdAt: Long,
    /** When the project's settings last changed. */
    val updatedAt: Long,
    /** Whether this is this device's Home: the project that is private to one person. Its name doesn't decide it. A device may have none. */
    val isHome: Boolean,
    /** False for a Home, this device's or one that another device made: every way of sharing it is refused. */
    val canBeShared: Boolean,
    /** The project's live cards, without AI cards and threads; present when asked for. */
    val cardCount: Int? = null,
    /** The project's live root cards, without AI cards and threads; present when asked for. */
    val rootCardCount: Int? = null,
)

/** How much a project holds and when it last changed, for showing projects in a list. */
data class ProjectCardActivity(
    /** The project's ID. */
    val projectId: String,
    /** The project's live cards, without AI cards and threads. */
    val cardCount: Int,
    /** When a card in the project last changed, moving one to the trash included; absent when it has no cards. */
    val lastCardChangeAt: Long? = null,
)

/** One of the person's projects whose cards aren't on this device. */
data class MissingProject(
    /** The project's ID. */
    val projectId: String,
    /** The project's name; null when Home's record of it can't be read. */
    val name: String? = null,
    /** Why its cards aren't here. removed_here: it was taken off this device. never_synced: only the device that made it has its cards, and that device has to sync it first. not_fetched: it is among this device's projects, but its first sync hasn't worked yet. cannot_open: Home lists it, but this device couldn't open it. */
    val reason: MissingProjectReason,
    /** Whether open_missing_project has what it needs. One that is not_fetched needs a sync instead. */
    val canBeOpened: Boolean,
    /** What went wrong, for a not_fetched project when it was last synced; null when nothing did. */
    val error: String? = null,
)

/**
 * What a project's people chose for it. The choices are part of the project, so everyone who has it shares them.
 * Each is off until somebody turns it on.
 */
data class ProjectSettings(
    /** Whether Git's own history names cards, files and storage locations as people do, rather than by ID. A Git server can read those names, even in an encrypted project. A project that isn't encrypted always has them. */
    val cardTitlesInGitHistory: Boolean,
)

/**
 * A device given access to a project's Git repository, such as a collaborator's phone added as a deploy key.
 *
 * Kept in the project, one file per device, so every device of the project sees it after a sync.
 */
data class ProjectDevice(
    /** The access key's ID on the Git host. */
    val deployKeyId: Long,
    /** The fingerprint of the device's public key, such as SHA256:... */
    val keyFingerprint: String,
    /** The repository the key was added to, such as owner/repo on the Git host, since a project's remote can change; null when unknown, so taken as the project's remote. */
    val repository: String? = null,
    /** The device's name as its request gave it; null when it gave none. */
    val deviceName: String? = null,
    /** The numeric ID of the account on the Git host that asked for the device, which never changes; null when the request came without one, such as a key pasted by hand. */
    val hostUserId: Long? = null,
    /** That account's login when the device was added; null with host_user_id. */
    val hostLogin: String? = null,
    /** The number of the request on the Git host, such as an issue's; null when there was none. */
    val requestNumber: Int? = null,
    /** When the device was added. */
    val addedAt: Long,
    /** The login of the account that added it; null when unknown. */
    val addedBy: String? = null,
)

/** A project to make. */
data class NewProject(
    /** The project's ID, for imports; omit for a new one. */
    val projectId: String? = null,
    /** The project's name. */
    val name: String,
    /** The directory for the project's repository, an absolute path; omit for one under this device's projects directory, named for the project. */
    val rootPath: String? = null,
    /** The Git remote to sync with; null or omitted for none. One Git does not accept is an invalid argument. */
    val gitRemoteUrl: String? = null,
    /** Who hosts the Git remote; null or omitted when unknown. */
    val gitProvider: String? = null,
    /** How the project's files are stored. */
    val privacyMode: NewProjectPrivacyMode = NewProjectPrivacyMode.ENCRYPTED_GIT,
    /** When the project was made, for imports, after the epoch; omit for now. */
    val createdAt: Long? = null,
    /** When the project's settings last changed, for imports, after the epoch; omit for when it was made. */
    val updatedAt: Long? = null,
    /** How to generate the project's ID and new card IDs. UUIDv7 IDs sort by creation time. Choose UUIDv4 for randomly ordered IDs that contain no timestamp. An explicitly supplied project ID stays as given. */
    val idScheme: NewProjectIdScheme = NewProjectIdScheme.UUID7,
)

/** A change to a project's settings. Each field left out keeps its value. */
data class ProjectUpdate(
    /** The project's name. */
    val name: String? = null,
    /** The Git remote to sync with; null for none. */
    val gitRemoteUrl: Change<String> = Change.Keep,
    /** Who hosts the Git remote; null when unknown. */
    val gitProvider: Change<String> = Change.Keep,
)

/** A change to a project's shared settings. Each field left out keeps its value. */
data class ProjectSettingsUpdate(
    /** Whether Git's own history names cards, files and storage locations as people do. This only affects changes made from now on: what is in the history already stays as it is. */
    val cardTitlesInGitHistory: Boolean? = null,
)

/** The projects operations of core's C API. Each fails with a [ContractException]. */
object Projects {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Make Home, with its welcome card, on a device that has no project; otherwise make sure the device knows its Home.
     * Home is named HOME_PROJECT_NAME, is encrypted_git, and holds one card with WELCOME_CARD as its
     * content. The check and the making happen together, so calling this again, or from a second
     * context, never makes a second Home. Projects that already exist keep their privacy mode. The app
     * decides when to call it: the daemon calls it when it starts, and does not serve it over HTTP.
     *
     * On a device from before Homes were marked, the encrypted project called HOME_PROJECT_NAME becomes Home, unless
     * somebody else could have it: it has synced, has other devices, or was opened from a file. Then it stays an
     * ordinary project and the device has no Home yet.
     */
    external fun ensureHomeProject(
        contextHandle: Long,
    ): HomeProject

    /**
     * Register a durable plain project in an empty context database.
     * The project must be an immediate child of the context's projects directory and
     * contain independent ordinary files. This preserves project and card identities,
     * rebuilds indexes, and leaves the durable files untouched. Encrypted projects are
     * not supported. No other operation may use this context during import.
     */
    external fun importProject(
        contextHandle: Long,
        projectRoot: String,
    ): Project

    /**
     * List the projects on this device.
     * Filters combine. Projects that tie in the order keep the order they were stored in.
     */
    external fun listProjects(
        contextHandle: Long,
        name: String? = null,
        updatedAfter: Long? = null,
        updatedBefore: Long? = null,
        order: ListProjectsOrder? = null,
        limit: Int = 100,
        offset: Int = 0,
        includeCardCounts: Boolean = false,
    ): List<ProjectListItem>

    /**
     * List each project's activity.
     * For every project on this device: how many live cards it has, and when a card in it last changed. One call
     * for a whole project list, so showing the list doesn't ask once per project.
     */
    external fun listProjectActivity(
        contextHandle: Long,
    ): List<ProjectCardActivity>

    /**
     * List the person's projects whose cards aren't on this device, by name, and why.
     * Home lists every project its person has. A device that has a Home opens the ones that have synced by itself, so
     * what is left here needs someone to know about it. On a device without a Home, only projects waiting for their
     * first sync are listed.
     */
    external fun listMissingProjects(
        contextHandle: Long,
        removed: Boolean = false,
    ): List<MissingProject>

    /**
     * Open a project from Home's list on this device, such as one that was taken off it.
     * A project whose folder is still here comes back with the cards in it, those that never synced included.
     * Otherwise its cards come with its next sync. A project that isn't in Home's list is NotFound. One that is here
     * already, that only another device has, or whose record can't be used, is a Conflict. One that was removed from
     * the list is in it again.
     */
    external fun openMissingProject(
        contextHandle: Long,
        projectId: String,
    ): Project

    /**
     * Remove a project from Home's list, on all of the person's devices.
     * For a project they are finished with, that isn't on this device. No device lists it or opens it by itself any
     * more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's key, so
     * open_missing_project can still bring it back.
     *
     * A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't be read, is
     * a Conflict. Doing it again changes nothing.
     */
    external fun removeMissingProject(
        contextHandle: Long,
        projectId: String,
    ): MissingProject

    /**
     * Make the Home a person already has, from another device, this device's Home too.
     * Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this Home is then
     * given every project on this device, with its key. The person's other projects follow from its list.
     *
     * The Home this device made when it first started goes. Anything the person put in it moves into the other first,
     * and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing changes. So is a
     * Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.
     *
     * If the Home this device made syncs, the person's other devices have it too. Both Homes sync first, which uses
     * the network. If they can't, it fails without being a Conflict, and can be tried again. The other devices then
     * follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its server.
     *
     * If the key of the Home this device made is gone, what this device's database can still tell moves: cards,
     * conversations, people, and what is known about attachments. The attachments themselves stay locked, and cards in
     * the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may still have it.
     * Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still have the key,
     * so that is KeyringUnavailable and nothing changes.
     *
     * Doing it again changes nothing.
     */
    external fun useProjectAsHome(
        contextHandle: Long,
        projectId: String,
    ): Project

    /** Fetch a project. */
    external fun getProject(
        contextHandle: Long,
        projectId: String,
    ): Project

    /**
     * Make a project.
     * Its repository is made, with its settings, and an encrypted project's key. An ID a project on this device has
     * is a Conflict. Making a project that was removed from this device makes it known here again.
     */
    external fun createProject(
        contextHandle: Long,
        project: NewProject,
    ): Project

    /**
     * Change a project's settings.
     * Each field left out keeps its value, and an update that changes nothing writes nothing. The settings are
     * committed to the project's repository; a Git remote is set there before it is stored, and one Git does not
     * accept is an invalid argument.
     *
     * A Home can't be given another name than HOME_PROJECT_NAME: a Conflict. Apps show their own word for it, in the
     * person's language.
     */
    external fun updateProject(
        contextHandle: Long,
        projectId: String,
        update: ProjectUpdate,
    ): Project

    /**
     * What a project's people chose for it.
     * A project that waits for its first sync doesn't have its settings yet, which is a Conflict.
     */
    external fun getProjectSettings(
        contextHandle: Long,
        projectId: String,
    ): ProjectSettings

    /**
     * Change what a project's people chose for it.
     * The choice is committed to the project's repository, so it reaches everyone who syncs it. An update that changes
     * nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a Conflict.
     */
    external fun updateProjectSettings(
        contextHandle: Long,
        projectId: String,
        update: ProjectSettingsUpdate,
    ): ProjectSettings

    /**
     * Remove a project from this device.
     * The project's files and keys are kept, and its removal is remembered, so that looking for projects does not
     * bring it back; making it again does. Returns the project as it was.
     *
     * This device's Home can't be removed: a Conflict. It holds what opens the person's other projects. Nor can a Home
     * that it is becoming part of, once the person's other devices may have been told. For a Home, that takes the
     * keyring.
     */
    external fun deleteProject(
        contextHandle: Long,
        projectId: String,
    ): Project

    /**
     * Record a device given access to the project's Git repository.
     * Writes it to the project, encrypted for an encrypted project, and commits it under a fixed subject, so the next
     * sync shares it. A device recorded again with the same deploy_key_id is updated: fields the new record leaves
     * empty keep their earlier values, and added_at keeps the earlier time. Returns the record as stored. A recovered
     * project that has not pulled yet is a Conflict: a commit there would start a history unrelated to its remote's.
     */
    external fun recordProjectDevice(
        contextHandle: Long,
        projectId: String,
        device: ProjectDevice,
    ): ProjectDevice

    /** List the devices recorded in the project, oldest first. */
    external fun listProjectDevices(
        contextHandle: Long,
        projectId: String,
    ): List<ProjectDevice>

    /**
     * Remove a device's record from the project, and commit that.
     * Only the record: removing the access on the Git host is the caller's. A device not recorded is NotFound.
     */
    external fun removeProjectDevice(
        contextHandle: Long,
        projectId: String,
        deployKeyId: Long,
    )
}
