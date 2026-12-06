package team.holder.android.git

import java.nio.ByteBuffer
import java.util.Base64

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
        appendLine(HEADER)
        repository?.let { appendLine("Repository: $it") }
        deviceName?.let { appendLine("Device: $it") }
        appendLine("Key: $publicKeyLine")
        append("Add this key to the repository as a deploy key with write access.")
    }

    /** The name of the file this request travels as, which Holder opens (see the manifest).
     * Names the project, so one device's requests for several projects are told apart. */
    fun fileName(projectName: String? = null): String =
        listOfNotNull(projectName, deviceName ?: "device", "key-request").joinToString("-") + ".$FILE_EXTENSION"

    /** The deploy key's title on the host, naming the device when known. The name comes from
     * the request, so it loses any `#`: only Holder's own suffix may name an account by ID (see
     * DeviceRequests.keyTitle). */
    fun titleFor(repo: String): String =
        listOfNotNull("Holder", repo, deviceName?.replace("#", "")?.take(MAX_DEVICE_NAME)).joinToString(" — ")

    sealed interface Parsed {
        data class Found(val request: DeviceKeyRequest) : Parsed
        data object NoKey : Parsed
        /** The text holds more than one request, so which details go with the key is unclear. */
        data object Ambiguous : Parsed
        /** Beside a complete key, the text holds one that is cut off or damaged, whose request's
         * details could otherwise be taken for the complete key's. */
        data object Incomplete : Parsed
    }

    companion object {
        /** The OpenSSH fingerprint of [publicKeyLine]'s key, `SHA256:` and the unpadded base64
         * of its blob's SHA-256, as `ssh-keygen -l` and GitHub show it. */
        fun fingerprint(publicKeyLine: String): String {
            val blob = Base64.getDecoder().decode(publicKeyLine.trim().split(Regex("""\s+"""))[1])
            val digest = java.security.MessageDigest.getInstance("SHA-256").digest(blob)
            return "SHA256:" + Base64.getEncoder().withoutPadding().encodeToString(digest)
        }

        const val FILE_EXTENSION = "hdk"
        private const val HEADER = "Holder device key request"
        private const val MAX_DEVICE_NAME = 60
        // Lines a wrapped key may continue onto; a key is at most a few hundred characters.
        private const val MAX_KEY_LINES = 12
        private val KEY_START = Regex(
            """(ssh-ed25519|ssh-rsa|ecdsa-sha2-nistp(?:256|384|521)|sk-ssh-ed25519@openssh\.com|""" +
                // Every key's Base64 starts with AAAA, the high bytes of its type name's length.
                """sk-ecdsa-sha2-nistp256@openssh\.com)[ \t]+(?=AAAA)""",
        )
        private val BASE64_RUN = Regex("""^[A-Za-z0-9+/=]+""")
        // Fields and wrapped lines may be quoted ("> ") by a mail client that forwards the request.
        private val QUOTE = Regex("""^[\s>]*""")
        private val FIELD = Regex("""^[\s>]*(Repository|Device):\s*(.+?)\s*$""", RegexOption.MULTILINE)

        /** Whether [text] looks like a device key request or a public key, complete or not. */
        fun looksLikeRequest(text: String): Boolean =
            text.contains(HEADER) || KEY_START.containsMatchIn(text)

        /** The request in [text]. A key comment is dropped: it can carry a user or host name the
         * owner doesn't need. A key a mail client wrapped onto several lines is joined back, and
         * only a key that decodes completely counts, so a cut-off one is never accepted. */
        fun parse(text: String): Parsed {
            // Every key in the text must be the same complete key: then the details, wherever
            // they are, can only belong to it.
            val found = KEY_START.findAll(text).map { start ->
                completeKey(start.groupValues[1], text, start.range.last + 1)
            }.toList()
            val keys = found.filterNotNull().toSet()
            if (keys.isEmpty()) return Parsed.NoKey
            if (null in found) return Parsed.Incomplete
            val fields = FIELD.findAll(text).groupBy({ it.groupValues[1] }, { it.groupValues[2] })
                .mapValues { (_, values) -> values.filter { it.isNotBlank() }.toSet() }
            if (keys.size > 1 || fields.values.any { it.size > 1 }) return Parsed.Ambiguous
            return Parsed.Found(
                DeviceKeyRequest(
                    publicKeyLine = keys.single(),
                    deviceName = fields["Device"]?.singleOrNull(),
                    repository = fields["Repository"]?.singleOrNull(),
                ),
            )
        }

        /** The key line whose Base64 starts at [from], joined across line breaks, or null when no
         * complete key of [type] can be read there. The shortest complete join wins, so a
         * following line that happens to be Base64 ("Add this key…") isn't swallowed. */
        private fun completeKey(type: String, text: String, from: Int): String? {
            val lines = text.substring(from).split('\n')
            val data = StringBuilder()
            for ((index, line) in lines.take(MAX_KEY_LINES).withIndex()) {
                val rest = if (index == 0) line else line.replaceFirst(QUOTE, "")
                val run = BASE64_RUN.find(rest)?.value ?: return null
                data.append(run)
                if (isCompleteKey(type, data.toString())) return "$type $data"
                // Text after the run on the same line ends the key: it can't continue further.
                if (run.length < rest.trimEnd().length) return null
            }
            return null
        }

        private fun isCompleteKey(type: String, base64: String): Boolean {
            val blob = try {
                Base64.getDecoder().decode(base64)
            } catch (_: IllegalArgumentException) {
                return false
            }
            return try {
                val buffer = ByteBuffer.wrap(blob)
                fun field(): ByteArray {
                    val length = buffer.int
                    require(length in 0..buffer.remaining())
                    return ByteArray(length).also { buffer.get(it) }
                }
                fun ecPoint(curve: String) {
                    require(String(field()) == curve)
                    val point = field()
                    val size = when (curve) {
                        "nistp256" -> 65
                        "nistp384" -> 97
                        else -> 133
                    }
                    require(point.size == size && point[0] == 4.toByte())
                }
                require(String(field()) == type)
                when (type) {
                    "ssh-ed25519" -> require(field().size == 32)
                    "ssh-rsa" -> {
                        require(field().isNotEmpty())
                        require(field().size >= 128)
                    }
                    "sk-ssh-ed25519@openssh.com" -> {
                        require(field().size == 32)
                        field()
                    }
                    "sk-ecdsa-sha2-nistp256@openssh.com" -> {
                        ecPoint("nistp256")
                        field()
                    }
                    else -> ecPoint(type.removePrefix("ecdsa-sha2-"))
                }
                !buffer.hasRemaining()
            } catch (_: RuntimeException) {
                false
            }
        }
    }
}
