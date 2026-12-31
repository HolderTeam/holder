package team.holder.android

import android.content.ClipData
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import java.io.File
import java.util.UUID

/** Holder Messages' MIME type, which the manifest opens too. */
const val HOLDER_MESSAGE_MIME_TYPE = "application/vnd.holder.message+json"

/** Long enough for a slow upload or a message sent later from its draft. */
internal const val SHARE_LIFETIME_MS = 60 * 60 * 1000L

/** Deletes everything in [root] last changed more than [SHARE_LIFETIME_MS] before [now]. */
internal fun pruneShares(root: File, now: Long) {
    root.listFiles()?.filter { now - it.lastModified() > SHARE_LIFETIME_MS }?.forEach { it.deleteRecursively() }
}

/** Sends [content] as a file named [fileName] through the share sheet, so it can go by email,
 * a messenger, Drive or Nearby Share. [text], when given, travels beside it as the message
 * body, for apps that drop attachments. Each share gets its own folder, so an app still sending
 * an earlier file keeps reading that file; shares older than [SHARE_LIFETIME_MS] are deleted,
 * since a recovery key shouldn't linger in the cache. */
fun shareFile(
    context: Context,
    fileName: String,
    content: String,
    chooserTitle: String,
    subject: String? = null,
    text: String? = null,
) {
    val root = File(context.cacheDir, "shared-files")
    pruneShares(root, System.currentTimeMillis())
    val dir = File(root, UUID.randomUUID().toString()).apply { mkdirs() }
    val file = File(dir, safeFileName(fileName))
    file.writeText(content)
    val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
    val send = Intent(Intent.ACTION_SEND).apply {
        type = HOLDER_MESSAGE_MIME_TYPE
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

/** Shares a line of text, such as a public key, with another app. */
fun shareText(context: Context, text: String, chooserTitle: String) {
    val send = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text)
    context.startActivity(Intent.createChooser(send, chooserTitle))
}

/** [name] with anything but letters, digits, dots, dashes and underscores replaced by `-`,
 * so a project or device name can't make a path or an awkward attachment name. */
internal fun safeFileName(name: String): String =
    name.replace(Regex("""[^\p{L}\p{N}._-]+"""), "-").trim('-', '.').ifEmpty { "holder" }
