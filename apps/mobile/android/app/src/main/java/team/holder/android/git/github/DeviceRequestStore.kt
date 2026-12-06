package team.holder.android.git.github

import android.content.Context

/** Device-local state for device requests; the issues themselves are the record.
 *
 * - The issue number of the request this device filed, per project and repository, so its Sync
 *   screen can show how it stands. Keyed by the repository too: issue numbers are per
 *   repository, and a project's remote can change.
 * - Whether this device adds collaborators' devices without asking, per project and repository.
 * - Which requests it has already notified about, and when it last checked. */
object DeviceRequestStore {
    private const val NOTIFIED = "notified"
    private const val LAST_CHECK = "last_check"

    private fun prefs(context: Context) = context.getSharedPreferences("device_requests", Context.MODE_PRIVATE)

    fun issueNumber(context: Context, projectId: String, repository: String): Int? =
        prefs(context).getInt(key(projectId, repository), 0).takeIf { it > 0 }

    fun set(context: Context, projectId: String, repository: String, number: Int?) {
        val key = key(projectId, repository)
        prefs(context).edit().apply { if (number == null) remove(key) else putInt(key, number) }.apply()
    }

    /** Off unless the owner turned it on for this project and repository. */
    fun autoApprove(context: Context, projectId: String, repository: String): Boolean =
        prefs(context).getBoolean("auto ${key(projectId, repository)}", false)

    fun setAutoApprove(context: Context, projectId: String, repository: String, on: Boolean) {
        prefs(context).edit().putBoolean("auto ${key(projectId, repository)}", on).apply()
    }

    /** Requests already notified about, as `owner/repo#number`. */
    fun notified(context: Context): Set<String> = prefs(context).getStringSet(NOTIFIED, emptySet()).orEmpty().toSet()

    fun setNotified(context: Context, keys: Set<String>) {
        prefs(context).edit().putStringSet(NOTIFIED, keys).apply()
    }

    /** Whether at least [intervalMs] has passed since the last background check; if so,
     * records [now] as the last one. */
    fun takeCheck(context: Context, now: Long, intervalMs: Long): Boolean {
        if (!isDue(now, prefs(context).getLong(LAST_CHECK, 0), intervalMs)) return false
        prefs(context).edit().putLong(LAST_CHECK, now).apply()
        return true
    }

    /** Due once [intervalMs] has passed, or when the clock went back. */
    internal fun isDue(now: Long, last: Long, intervalMs: Long): Boolean = now - last !in 0 until intervalMs

    private fun key(projectId: String, repository: String) = "$projectId ${repository.lowercase()}"
}
