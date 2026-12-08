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

/** The name a file app gives the file at [uri], or null when it gives none. */
fun displayNameOf(context: Context, uri: Uri): String? = runCatching {
    context.contentResolver.query(uri, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
        val index = cursor.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME)
        if (index >= 0 && cursor.moveToFirst()) cursor.getString(index) else null
    }
}.getOrNull()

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

/** What a Holder Message file (.holder, by email, Files or Drive) declares itself to be, read by
 * its contents rather than its name, which providers often don't pass on. Only sorted here, as a
 * file can arrive before Holder's store is open: core reads it properly when it's used (Import
 * Project for a recovery key, [deviceKeyRequestFrom] for a device request). */
sealed interface OpenedFile {
    data class RecoveryKey(val text: String) : OpenedFile
    data class DeviceRequest(val text: String) : OpenedFile

    /** A Holder Message this Holder can't use, such as a kind it doesn't know; [reason] says so,
     * for the person. Never read any other way. */
    data class Refused(val reason: String) : OpenedFile

    /** Not a Holder Message at all: plain text, a bare key, or another app's file. */
    data object NotAMessage : OpenedFile

    companion object {
        private const val FORMAT = "holder-message"

        fun of(text: String): OpenedFile {
            val message = try {
                JSONObject(text.trim())
            } catch (_: JSONException) {
                null
            }
            if (message?.opt("format") != FORMAT) {
                // Judged by what it claims to be, not by whether it parses: a cut-off message must
                // never pass for a bare key, which would lose the repository it names.
                return if (text.contains("\"$FORMAT\"")) Refused("This Holder file is damaged. Ask for a new one.") else NotAMessage
            }
            return when (message.optString("type")) {
                "recovery.key" -> RecoveryKey(text)
                "device.request" -> DeviceRequest(text)
                else -> Refused("This is a kind of Holder file this version doesn't know. Update Holder to open it.")
            }
        }

        /** Whether [text], a recovery key message, is a plain project's file, which needs no password. */
        fun isPlainProjectFile(text: String): Boolean = try {
            JSONObject(text.trim()).optJSONObject("payload")?.has("plain_project") == true
        } catch (_: JSONException) {
            false
        }
    }
}

/** The device request in message [text], as core reads it: a complete key, a tidy name. */
fun deviceKeyRequestFrom(text: String): DeviceKeyRequest {
    val request = requireNotNull(HolderNative.readHolderMessage(text).deviceRequest) { "That file isn't a device request." }
    return DeviceKeyRequest(request.publicKey, request.deviceName, request.repository)
}
