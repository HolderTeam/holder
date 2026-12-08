// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** What the message is. */
enum class HolderMessageSummaryType(val value: String) {
    RECOVERY_KEY("recovery.key"),
    DEVICE_REQUEST("device.request"),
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
}
