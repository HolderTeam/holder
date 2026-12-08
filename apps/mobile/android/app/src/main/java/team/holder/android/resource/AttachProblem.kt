package team.holder.android.resource

import team.holder.android.resource.drive.GoogleDriveAuthException

/** Why [fileName] couldn't be attached, in a sentence for the person. A missing Google Drive
 * connection says where to make one, since attaching stores the file there. */
fun attachProblem(fileName: String, failure: Throwable): String = when (failure) {
    // Short enough for a toast, which Android cuts at two lines.
    is GoogleDriveAuthException -> "\"$fileName\" isn't attached: connect Google Drive in Settings → Storage."
    else -> "\"$fileName\" isn't attached: ${failure.message ?: failure::class.java.simpleName}"
}
