package team.holder.android.git

/** A device asking a repository's owner to add its SSH key, as text that can go through any
 * channel. The owner's Holder reads it back with [parse]; a bare public key line, such as one
 * copied from the desktop app, is accepted too. */
data class DeviceKeyRequest(
    val publicKeyLine: String,
    val deviceName: String? = null,
    /** `owner/repo`, when the requesting device knows it. */
    val repository: String? = null,
) {
    fun toText(): String = buildString {
        appendLine("Holder device key request")
        repository?.let { appendLine("Repository: $it") }
        deviceName?.let { appendLine("Device: $it") }
        appendLine("Key: $publicKeyLine")
        append("Add this key to the repository as a deploy key with write access.")
    }

    /** The deploy key's title on the host, naming the device when known. */
    fun titleFor(repo: String): String =
        listOfNotNull("Holder", repo, deviceName?.take(MAX_DEVICE_NAME)).joinToString(" — ")

    companion object {
        private const val MAX_DEVICE_NAME = 60
        private val KEY_LINE = Regex(
            """(?:ssh-ed25519|ssh-rsa|ecdsa-sha2-nistp(?:256|384|521)|sk-ssh-ed25519@openssh\.com|""" +
                """sk-ecdsa-sha2-nistp256@openssh\.com)\s+[A-Za-z0-9+/]+={0,3}""",
        )
        // Fields may be quoted ("> ") by a mail client that forwards the request.
        private val FIELD = Regex("""^[\s>]*(Repository|Device):\s*(.+?)\s*$""", RegexOption.MULTILINE)

        /** The request in [text], or null when it contains no SSH public key. A key comment is
         * dropped: it can carry a user or host name the owner doesn't need. */
        fun parse(text: String): DeviceKeyRequest? {
            val key = KEY_LINE.find(text)?.value ?: return null
            val fields = FIELD.findAll(text).associate { it.groupValues[1] to it.groupValues[2] }
            return DeviceKeyRequest(
                publicKeyLine = key.replace(Regex("""\s+"""), " "),
                deviceName = fields["Device"]?.takeIf { it.isNotBlank() },
                repository = fields["Repository"]?.takeIf { it.isNotBlank() },
            )
        }
    }
}
