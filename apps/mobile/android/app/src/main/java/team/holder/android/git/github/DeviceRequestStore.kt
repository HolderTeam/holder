package team.holder.android.git.github

import android.content.Context

/** The issue number of the request this device filed for each project and repository, so its
 * Sync screen can show how it stands. Keyed by the repository too: issue numbers are per
 * repository, and a project's remote can change. Device-local: the issue itself is the record. */
object DeviceRequestStore {
    private fun prefs(context: Context) = context.getSharedPreferences("device_requests", Context.MODE_PRIVATE)

    fun issueNumber(context: Context, projectId: String, repository: String): Int? =
        prefs(context).getInt(key(projectId, repository), 0).takeIf { it > 0 }

    fun set(context: Context, projectId: String, repository: String, number: Int?) {
        val key = key(projectId, repository)
        prefs(context).edit().apply { if (number == null) remove(key) else putInt(key, number) }.apply()
    }

    private fun key(projectId: String, repository: String) = "$projectId ${repository.lowercase()}"
}
