package team.holder.android

import android.content.Context
import android.net.Uri
import org.json.JSONException
import org.json.JSONObject

/** Project files are well under this; anything bigger isn't one. */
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

/** What a Holder Message file (.holder, by email, Files or Drive) declares itself to be, read by
 * its contents rather than its name, which providers often don't pass on. Only sorted here, as a
 * file can arrive before Holder's store is open: core reads it properly when it's used (Import
 * Project). */
sealed interface OpenedFile {
    data class RecoveryKey(val text: String) : OpenedFile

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
                // From an earlier Holder, when each device had to be added to the repository.
                "device.request" -> Refused(
                    "Holder no longer needs this file. Share the project with the person instead: they sign in to GitHub, and their devices can sync.",
                )
                else -> Refused("This is a kind of Holder file this version doesn't know. Update Holder to open it.")
            }
        }

        private const val INVITATION = "github_invitation_id"

        /** [text], a project's file, naming the GitHub invitation of whoever it's for, so their
         * Holder can accept it. Outside the encryption, as nobody else can use it. */
        fun withInvitation(text: String, invitationId: Long?): String {
            if (invitationId == null) return text
            val message = JSONObject(text)
            message.getJSONObject("payload").put(INVITATION, invitationId)
            return message.toString()
        }

        /** The invitation [text], a project's file, names; null when it names none. */
        fun invitationIn(text: String): Long? = try {
            (JSONObject(text.trim()).optJSONObject("payload")?.opt(INVITATION) as? Number)?.toLong()?.takeIf { it > 0 }
        } catch (_: JSONException) {
            null
        }

        /** Whether [text], a recovery key message, is a plain project's file, which needs no password. */
        fun isPlainProjectFile(text: String): Boolean = try {
            JSONObject(text.trim()).optJSONObject("payload")?.has("plain_project") == true
        } catch (_: JSONException) {
            false
        }
    }
}
