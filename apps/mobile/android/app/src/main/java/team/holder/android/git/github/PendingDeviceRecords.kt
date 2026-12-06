package team.holder.android.git.github

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import team.holder.android.contract.ProjectDevice

/** Devices given access to a project's repository whose record couldn't be written to the
 * project yet, such as a recovered project that hasn't pulled. Kept here, apart from the request
 * that asked for them, so recording them later needs no check: the key was already added. */
object PendingDeviceRecords {
    private fun prefs(context: Context) = context.getSharedPreferences("pending_device_records", Context.MODE_PRIVATE)

    fun projects(context: Context): Set<String> = prefs(context).all.keys

    fun pending(context: Context, projectId: String): List<ProjectDevice> =
        decode(prefs(context).getString(projectId, null))

    /** Queues [device] for [projectId], replacing any queued for the same key. */
    @Synchronized
    fun add(context: Context, projectId: String, device: ProjectDevice) {
        val devices = pending(context, projectId).filter { it.deployKeyId != device.deployKeyId } + device
        prefs(context).edit().putString(projectId, encode(devices)).commit()
    }

    @Synchronized
    fun remove(context: Context, projectId: String, deployKeyId: Long) {
        val devices = pending(context, projectId).filter { it.deployKeyId != deployKeyId }
        prefs(context).edit().apply {
            if (devices.isEmpty()) remove(projectId) else putString(projectId, encode(devices))
        }.commit()
    }

    fun clear(context: Context, projectId: String) {
        prefs(context).edit().remove(projectId).commit()
    }

    internal fun encode(devices: List<ProjectDevice>): String = JSONArray(
        devices.map { device ->
            JSONObject().apply {
                put("deploy_key_id", device.deployKeyId)
                put("key_fingerprint", device.keyFingerprint)
                put("added_at", device.addedAt)
                device.deviceName?.let { put("device_name", it) }
                device.hostUserId?.let { put("host_user_id", it) }
                device.hostLogin?.let { put("host_login", it) }
                device.requestNumber?.let { put("request_number", it) }
                device.addedBy?.let { put("added_by", it) }
            }
        },
    ).toString()

    /** A queue that doesn't read back is dropped rather than retried forever. */
    internal fun decode(text: String?): List<ProjectDevice> {
        if (text == null) return emptyList()
        return runCatching {
            val items = JSONArray(text)
            (0 until items.length()).map { index ->
                val item = items.getJSONObject(index)
                ProjectDevice(
                    deployKeyId = item.getLong("deploy_key_id"),
                    keyFingerprint = item.getString("key_fingerprint"),
                    deviceName = item.optStringOrNull("device_name"),
                    hostUserId = if (item.has("host_user_id")) item.getLong("host_user_id") else null,
                    hostLogin = item.optStringOrNull("host_login"),
                    requestNumber = if (item.has("request_number")) item.getInt("request_number") else null,
                    addedAt = item.getLong("added_at"),
                    addedBy = item.optStringOrNull("added_by"),
                )
            }
        }.getOrDefault(emptyList())
    }

    private fun JSONObject.optStringOrNull(key: String): String? = if (has(key)) getString(key) else null
}
