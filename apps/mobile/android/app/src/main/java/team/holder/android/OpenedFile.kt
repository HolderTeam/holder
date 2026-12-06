package team.holder.android

import android.content.Context
import android.net.Uri
import org.json.JSONException
import org.json.JSONObject
import team.holder.android.git.DeviceKeyRequest

/** Recovery keys and device key requests are well under this; anything bigger isn't one. */
private const val MAX_OPENED_FILE_BYTES = 64 * 1024

/** The text of a small file at [uri], or null when it is bigger than any file Holder opens. */
fun readSmallTextFile(context: Context, uri: Uri): String? =
    context.contentResolver.openInputStream(uri)?.use { input ->
        val bytes = input.readNBytesCompat(MAX_OPENED_FILE_BYTES + 1)
        if (bytes.size > MAX_OPENED_FILE_BYTES) null else bytes.toString(Charsets.UTF_8)
    }

private fun java.io.InputStream.readNBytesCompat(limit: Int): ByteArray {
    val out = java.io.ByteArrayOutputStream()
    val buffer = ByteArray(8192)
    while (out.size() < limit) {
        val read = read(buffer, 0, minOf(buffer.size, limit - out.size()))
        if (read < 0) break
        out.write(buffer, 0, read)
    }
    return out.toByteArray()
}

/** What a file Holder was opened on (a .hrk or .hdk, by email, Files or Drive) holds, by its
 * contents rather than its name, which providers often don't pass on. */
sealed interface OpenedFile {
    data class RecoveryToken(val text: String) : OpenedFile
    data class KeyRequest(val request: DeviceKeyRequest) : OpenedFile
    /** A device key request with its key cut off or mixed with another. */
    data object DamagedKeyRequest : OpenedFile
    data object Unknown : OpenedFile

    companion object {
        fun of(text: String): OpenedFile = when (val parsed = DeviceKeyRequest.parse(text)) {
            is DeviceKeyRequest.Parsed.Found -> KeyRequest(parsed.request)
            DeviceKeyRequest.Parsed.NoKey -> when {
                isRecoveryToken(text) -> RecoveryToken(text)
                DeviceKeyRequest.looksLikeRequest(text) -> DamagedKeyRequest
                else -> Unknown
            }
            else -> DamagedKeyRequest
        }

        /** A recovery token is a JSON object carrying the PIN's key derivation and the wrapped
         * key, or a plain project's file, which names the project and its remote. */
        private fun isRecoveryToken(text: String): Boolean = try {
            val token = JSONObject(text.trim())
            (token.has("kdf") && token.has("cipher")) || token.has("plain_project")
        } catch (_: JSONException) {
            false
        }

        /** Whether [text] is a plain project's file, which needs no password. */
        fun isPlainProjectFile(text: String): Boolean = try {
            JSONObject(text.trim()).has("plain_project")
        } catch (_: JSONException) {
            false
        }
    }
}
