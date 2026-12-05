package team.holder.android

import android.content.ClipData
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import java.io.File

/** Sends [content] as a file named [fileName] through the share sheet, so it can go by email,
 * a messenger, Drive or Nearby Share. [text], when given, travels beside it as the message
 * body, for apps that drop attachments. Only the most recently shared file is kept: each
 * share replaces the last, since a recovery key shouldn't linger in the cache. */
fun shareFile(
    context: Context,
    fileName: String,
    content: String,
    chooserTitle: String,
    subject: String? = null,
    text: String? = null,
) {
    val dir = File(context.cacheDir, "shared-files")
    dir.deleteRecursively()
    dir.mkdirs()
    val file = File(dir, safeFileName(fileName))
    file.writeText(content)
    val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
    val send = Intent(Intent.ACTION_SEND).apply {
        type = "application/octet-stream"
        putExtra(Intent.EXTRA_STREAM, uri)
        subject?.let { putExtra(Intent.EXTRA_SUBJECT, it) }
        text?.let { putExtra(Intent.EXTRA_TEXT, it) }
        // The chooser passes the read grant on to the app picked from it.
        clipData = ClipData.newRawUri(fileName, uri)
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    // Holder accepts shared files as new cards, which isn't where these are going.
    val ownTargets = context.packageManager.queryIntentActivities(send, 0)
        .map { it.activityInfo }
        .filter { it.packageName == context.packageName }
        .map { ComponentName(it.packageName, it.name) }
    context.startActivity(
        Intent.createChooser(send, chooserTitle).putExtra(Intent.EXTRA_EXCLUDE_COMPONENTS, ownTargets.toTypedArray()),
    )
}

/** [name] with anything but letters, digits, dots, dashes and underscores replaced by `-`,
 * so a project or device name can't make a path or an awkward attachment name. */
internal fun safeFileName(name: String): String =
    name.replace(Regex("""[^\p{L}\p{N}._-]+"""), "-").trim('-', '.').ifEmpty { "holder" }
