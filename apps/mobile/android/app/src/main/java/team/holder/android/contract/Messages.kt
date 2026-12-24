// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** What the message is. */
enum class HolderMessageSummaryType(val value: String) {
    RECOVERY_KEY("recovery.key"),
    DEVICE_REQUEST("device.request"),
}

/** What was found. */
enum class DeviceRequestReadingStatus(val value: String) {
    FOUND("found"),
    NO_KEY("no_key"),
    AMBIGUOUS("ambiguous"),
    INCOMPLETE("incomplete"),
    INVALID_DETAILS("invalid_details"),
}

/** The decision. Only approve means the device may be added. */
enum class DeviceRequestVerdictDecision(val value: String) {
    APPROVE("approve"),
    UNREADABLE("unreadable"),
    CHANGED("changed"),
    EDITED("edited"),
    NOT_ALLOWED("not_allowed"),
    UNCONFIRMED("unconfirmed"),
}

/** A device asking to be added to a project's repository with its own SSH key. */
data class DeviceRequest(
    /** The device's OpenSSH public key line, without a comment. */
    val publicKey: String,
    /** The device's name, as its owner would know it. */
    val deviceName: String? = null,
    /** The repository as owner/repo, when the device knows it. */
    val repository: String? = null,
)

/**
 * What a message is, read without acting on it. A recovery key's payload stays sealed: importing it takes its
 * password.
 */
data class HolderMessageSummary(
    /** The message's ID. */
    val id: String,
    /** What the message is. */
    val type: HolderMessageSummaryType,
    /** When the message was made, as its sender's clock had it. */
    val createdAt: Long,
    /** The project the message is about. A recovery key names none: its project stays inside its encryption. */
    val projectId: String? = null,
    /** That project's name, as the sender named it; absent for a recovery key. */
    val projectName: String? = null,
    /** The device that sent it, as the sender named it. */
    val fromDevice: String? = null,
    /** For a device request, what the device asks. */
    val deviceRequest: DeviceRequest? = null,
)

/** A message written for sending. */
data class HolderMessageFile(
    /** The message's ID. */
    val id: String,
    /** The message as its file holds it. */
    val message: String,
    /** A name for its file, ending .holder. */
    val fileName: String,
)

/** What a text holds. */
data class DeviceRequestReading(
    /** What was found. */
    val status: DeviceRequestReadingStatus,
    /** The request, when status is found. */
    val request: DeviceRequest? = null,
)

/** A device request written as text, and as the issue that carries it. */
data class DeviceRequestIssueText(
    /** The request as plain text, for sending by hand. */
    val text: String,
    /** The issue's title. */
    val title: String,
    /** The issue's body: the text, and an ID of its own. */
    val body: String,
    /** The label that marks the issue as a device request. It proves nothing about who made it. */
    val label: String,
)

/** Whether to add a device. */
data class DeviceRequestVerdict(
    /** The decision. Only approve means the device may be added. */
    val decision: DeviceRequestVerdictDecision,
)

/** What a collaborator's permission allows. */
data class PushPermission(
    /** Whether it lets them push. */
    val canPush: Boolean,
)

/** How a device's key is named on the Git host and recognised. */
data class DeviceKeyDescription(
    /** The deploy key's title. It ends with the account's login and ID when there is one: only the repository's admins can set a key's title, so that says whose device it is. */
    val title: String,
    /** The key's fingerprint, SHA256:..., as ssh-keygen and GitHub show it. */
    val keyFingerprint: String,
)

/** Whose device a deploy key is for, from its title. */
data class DeviceKeyOwner(
    /** The key's ID on the host. */
    val deployKeyId: Long,
    /** The account Holder added it for; null for a key Holder didn't title for one, such as one added by hand. */
    val accountId: Long? = null,
    /** That account's login when the key was added; null with account_id. */
    val login: String? = null,
    /** The device's name; null with account_id, or when its request gave none. */
    val deviceName: String? = null,
)

/** A message to read. */
data class HolderMessageRead(
    /** The message as its file holds it. */
    val message: String,
)

/** A device request to write as a message. */
data class DeviceRequestMessageRequest(
    /** What the device asks. */
    val request: DeviceRequest,
    /** The project the request is about. */
    val projectId: String? = null,
    /** The project's name, shown to whoever opens the message. */
    val projectName: String? = null,
)

/** Text that may hold a device request, such as a pasted message. */
data class DeviceRequestText(
    /** The text. */
    val text: String,
)

/** A device request's issue, as the Git host reports it now. */
data class DeviceRequestIssue(
    /** The numeric ID of the account that filed it, which never changes. */
    val authorId: Long,
    /** Whether it is open. */
    val open: Boolean,
    /** Its labels' names. */
    val labels: List<String>,
    /** Its body. */
    val body: String,
)

/** What a decision to add a device rests on. */
data class DeviceRequestCheck(
    /** The repository the issue is on, as owner/repo. */
    val repository: String,
    /** The account that filed the request, as the owner was shown it. */
    val shownAuthorId: Long,
    /** The request, as the owner was shown it. */
    val shownRequest: DeviceRequest,
    /** The issue, fetched again for this decision. */
    val issue: DeviceRequestIssue,
    /** Whether the device would be added without the owner looking. An edited issue is then left for them. */
    val automatic: Boolean,
    /** Whether the issue was edited after it was filed; null when that couldn't be confirmed. Only an automatic decision uses it. */
    val edited: Boolean? = null,
    /** The author's permission on the repository now, as the host names it; null when it couldn't be confirmed. */
    val permission: String? = null,
)

/** An account on the Git host. */
data class GitHostAccount(
    /** Its numeric ID, which never changes. */
    val accountId: Long,
    /** Its login now. */
    val login: String,
)

/** A device's key to describe. */
data class DeviceKeyDescriptionRequest(
    /** The device's request. Its own repository is not used. */
    val request: DeviceRequest,
    /** The repository the key is for, as owner/repo. */
    val repository: String,
    /** The account that asked, as the host reports it; null for a key that came without one, such as in a file. */
    val account: GitHostAccount? = null,
)

/** A deploy key as the Git host lists it. */
data class RepositoryDeviceKey(
    /** Its ID on the host. */
    val deployKeyId: Long,
    /** Its title. */
    val title: String,
)

/** A repository's deploy keys. */
data class RepositoryDeviceKeys(
    /** The keys, as the host lists them. */
    val keys: List<RepositoryDeviceKey>,
)

/** What a search for leftover keys compares. */
data class LeftoverDeviceKeySearch(
    /** The repository's deploy keys, as the host lists them. */
    val keys: List<RepositoryDeviceKey>,
    /** The repository's direct collaborators, with its owner. Only their IDs are compared, as logins can change. */
    val members: List<GitHostAccount>,
)

/** The messages operations of core's C API. Each fails with a [ContractException]. */
object Messages {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big, or has
     * a format version or type this Holder doesn't know is InvalidArgument.
     */
    external fun readHolderMessage(
        contextHandle: Long,
        request: HolderMessageRead,
    ): HolderMessageSummary

    /**
     * Write a device request as a Holder Message for its sender to deliver. A public key that isn't a complete
     * OpenSSH key is InvalidArgument; its comment is dropped.
     */
    external fun writeDeviceRequestMessage(
        contextHandle: Long,
        request: DeviceRequestMessageRequest,
    ): HolderMessageFile

    /**
     * Find the device request in a text, such as an issue's body or a pasted message.
     * A bare public key is a request without details. Quoting and line wrapping by a mail client are undone, and a
     * key's comment is dropped. Only a complete key counts, and every key in the text must be the same one, so the
     * details can only belong to it.
     */
    external fun readDeviceRequestText(
        request: DeviceRequestText,
    ): DeviceRequestReading

    /**
     * Write a device request as text, and as an issue for the repository's owner to find.
     * read_device_request_text reads either back. A key that isn't complete, a repository that isn't owner/repo or a
     * name that is too long is InvalidArgument.
     */
    external fun writeDeviceRequestIssue(
        request: DeviceRequest,
    ): DeviceRequestIssueText

    /**
     * Decide whether a device that asked through an issue may be added.
     * The issue must still be the request the owner was shown: open, labelled, from the same account and asking for
     * the same thing, for this repository. Its author must be able to push now. An automatic decision also needs the
     * issue never to have been edited. Anything unconfirmed is never approved.
     */
    external fun checkDeviceRequest(
        check: DeviceRequestCheck,
    ): DeviceRequestVerdict

    /** Whether a collaborator's permission, as GitHub names it (admin, write, read or none), lets them push. */
    external fun readPushPermission(
        permission: String,
    ): PushPermission

    /** Give the title to add a device's key under, and its fingerprint. */
    external fun describeDeviceKey(
        request: DeviceKeyDescriptionRequest,
    ): DeviceKeyDescription

    /**
     * Say whose device each of a repository's deploy keys is for, in the order given.
     * Only the end of a title that describe_device_key wrote counts: the device's name before it is the requester's.
     */
    external fun readDeviceKeyOwners(
        request: RepositoryDeviceKeys,
    ): List<DeviceKeyOwner>

    /**
     * Find the keys Holder added for accounts that are not among a repository's direct collaborators.
     * These are only candidates: an organization's team can give access too, so check each account's permission before
     * removing its key. Keys added by hand are left out.
     */
    external fun findLeftoverDeviceKeys(
        request: LeftoverDeviceKeySearch,
    ): List<DeviceKeyOwner>
}
