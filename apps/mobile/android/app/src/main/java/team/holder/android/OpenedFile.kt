package team.holder.android

import org.json.JSONException
import org.json.JSONObject
import team.holder.android.git.DeviceKeyRequest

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

        /** A recovery token is a JSON object carrying the PIN's key derivation and the wrapped key. */
        private fun isRecoveryToken(text: String): Boolean = try {
            val token = JSONObject(text.trim())
            token.has("kdf") && token.has("cipher")
        } catch (_: JSONException) {
            false
        }
    }
}
