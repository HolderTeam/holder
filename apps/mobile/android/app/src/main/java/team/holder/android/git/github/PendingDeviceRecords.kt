package team.holder.android.git.github

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import team.holder.android.contract.ProjectDevice

/** A device given access to [repository] (`owner/repo`) whose record is waiting to be written to
 * the project. The record only belongs there while the project still syncs with [repository]. */
data class PendingDeviceRecord(val repository: String, val device: ProjectDevice)

/** Devices given access to a project's repository whose record couldn't be written to the
 * project yet, such as a recovered project that hasn't pulled. Kept here, apart from the request
 * that asked for them, so recording them later needs no check: the key was already added. */
object PendingDeviceRecords {
    private fun prefs(context: Context) = context.getSharedPreferences("pending_device_records", Context.MODE_PRIVATE)

    fun projects(context: Context): Set<String> = prefs(context).all.keys

    fun pending(context: Context, projectId: String): List<PendingDeviceRecord> =
        decode(prefs(context).getString(projectId, null))

    /** Queues [record] for [projectId], merged with any queued for the same key on the same
     * repository; false when it couldn't be saved. */
    @Synchronized
    fun add(context: Context, projectId: String, record: PendingDeviceRecord): Boolean {
        val queued = pending(context, projectId)
        val same = queued.firstOrNull { it.sameKey(record) }
        val merged = if (same == null) record else record.copy(device = merge(same.device, record.device))
        return save(context, projectId, queued.filterNot { it.sameKey(record) } + merged)
    }

    /** Removes [record] once it's written, unless a newer one for the same key replaced it. */
    @Synchronized
    fun remove(context: Context, projectId: String, record: PendingDeviceRecord) {
        save(context, projectId, pending(context, projectId).filter { it != record })
    }

    fun clear(context: Context, projectId: String) {
        prefs(context).edit().remove(projectId).commit()
    }

    private fun save(context: Context, projectId: String, records: List<PendingDeviceRecord>): Boolean =
        prefs(context).edit().apply {
            if (records.isEmpty()) remove(projectId) else putString(projectId, encode(records))
        }.commit()

    private fun PendingDeviceRecord.sameKey(other: PendingDeviceRecord) =
        repository.equals(other.repository, ignoreCase = true) && device.deployKeyId == other.device.deployKeyId

    /** [newer], keeping what [older] knew where [newer] knows nothing, and the earlier time: as
     * core merges a key recorded again. */
    internal fun merge(older: ProjectDevice, newer: ProjectDevice): ProjectDevice = newer.copy(
        deviceName = newer.deviceName ?: older.deviceName,
        hostUserId = newer.hostUserId ?: older.hostUserId,
        hostLogin = newer.hostLogin ?: older.hostLogin,
        requestNumber = newer.requestNumber ?: older.requestNumber,
        addedBy = newer.addedBy ?: older.addedBy,
        addedAt = minOf(newer.addedAt, older.addedAt),
    )

    internal fun encode(records: List<PendingDeviceRecord>): String = JSONArray(
        records.map { (repository, device) ->
            JSONObject().apply {
                put("repository", repository)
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
    internal fun decode(text: String?): List<PendingDeviceRecord> {
        if (text == null) return emptyList()
        return runCatching {
            val items = JSONArray(text)
            (0 until items.length()).map { index ->
                val item = items.getJSONObject(index)
                PendingDeviceRecord(
                    repository = item.getString("repository"),
                    device = ProjectDevice(
                        deployKeyId = item.getLong("deploy_key_id"),
                        keyFingerprint = item.getString("key_fingerprint"),
                        deviceName = item.optStringOrNull("device_name"),
                        hostUserId = if (item.has("host_user_id")) item.getLong("host_user_id") else null,
                        hostLogin = item.optStringOrNull("host_login"),
                        requestNumber = if (item.has("request_number")) item.getInt("request_number") else null,
                        addedAt = item.getLong("added_at"),
                        addedBy = item.optStringOrNull("added_by"),
                    ),
                )
            }
        }.getOrDefault(emptyList())
    }

    private fun JSONObject.optStringOrNull(key: String): String? = if (has(key)) getString(key) else null
}
