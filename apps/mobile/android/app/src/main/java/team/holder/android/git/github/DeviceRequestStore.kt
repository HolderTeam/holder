package team.holder.android.git.github

import android.content.Context

/** The issue number of the request this device filed for each project, so its Sync screen can
 * show how it stands. Device-local: the issue itself is the record. */
object DeviceRequestStore {
    private fun prefs(context: Context) = context.getSharedPreferences("device_requests", Context.MODE_PRIVATE)

    fun issueNumber(context: Context, projectId: String): Int? =
        prefs(context).getInt(projectId, 0).takeIf { it > 0 }

    fun set(context: Context, projectId: String, number: Int?) {
        prefs(context).edit().apply { if (number == null) remove(projectId) else putInt(projectId, number) }.apply()
    }
}
