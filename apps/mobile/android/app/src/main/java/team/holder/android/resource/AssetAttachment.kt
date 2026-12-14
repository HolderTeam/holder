package team.holder.android.resource

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import java.io.File
import java.util.UUID
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.resource.drive.GoogleDriveConnection

/**
 * Copies [uri] (as picked from the system photo picker or a general document picker) into
 * holder-core's Resource/Asset model, attached to [cardId] in [projectId] -- ensuring a
 * Location for [providerId] exists first (see
 * [ConnectedStorageProviders.ensureLocationForProject]). Defaults to Google Drive, the only
 * storage backend exposed to Android today, but doesn't hard-code it: a second provider is a
 * different [providerId], not a different function. Returns the Markdown reference to insert
 * into the card's body (`![label](holder://resource/<id>)`, the same scheme holder-desktop
 * already renders -- see `HolderMarkdownViewer`) -- inserting it is the caller's job, not this
 * function's; [team.holder.android.ui.screens.ResourcesScreen]'s attach flow deliberately
 * skips that step, since [HolderNative.importAsset] already links the card to the resource on
 * its own.
 */
suspend fun attachPickedFile(
    context: Context,
    projectId: String,
    cardId: String,
    uri: Uri,
    providerId: String = GoogleDriveConnection.PROVIDER_ID,
): String =
    withContext(Dispatchers.IO) {
        val location = ConnectedStorageProviders.ensureLocationForProject(context, projectId, providerId)
        val displayName = queryDisplayName(context, uri) ?: "file"
        val extension = context.contentResolver.getType(uri)
            ?.let { MimeTypeMap.getSingleton().getExtensionFromMimeType(it) }
        val stagedFile = stagedImportFile(File(context.cacheDir, "attach-staging"), displayName, extension)
        try {
            val opened = context.contentResolver.openInputStream(uri)
                ?: error("could not open the picked file")
            opened.use { input -> stagedFile.outputStream().use { output -> input.copyTo(output) } }

            val result = HolderNative.importAsset(projectId, cardId, location.locationId, stagedFile.absolutePath)
            finishAttachmentImport(displayName, result.resourceId) {
                val resource = HolderNative.getResource(projectId, result.resourceId)
                val asset = resource.assets.single { it.assetId == result.assetId }
                queueAttachmentIndex(context, projectId, asset, stagedFile)
            }
        } finally {
            stagedFile.parentFile?.deleteRecursively()
        }
    }

/**
 * Where to copy a picked file before import. Core names the resource after the file, so the file
 * keeps its real name; a fresh folder for each import keeps two files of the same name apart.
 * Core decides the file's type from its extension, so a name without one (such as ".pdf" or
 * "Scan") takes [extension], the one the picker's type implies. A name too long for the file
 * system is shortened before its extension.
 */
internal fun stagedImportFile(staging: File, displayName: String, extension: String? = null): File {
    var name = File(displayName).name.ifBlank { "file" }
    val dot = name.lastIndexOf('.')
    if (!extension.isNullOrBlank() && (dot <= 0 || dot == name.lastIndex)) {
        name = if (name.equals(".$extension", ignoreCase = true)) "file$name" else "$name.$extension"
    }
    val folder = File(staging, UUID.randomUUID().toString()).apply { mkdirs() }
    return File(folder, fitFileName(name))
}

/** File systems allow a name of at most 255 bytes. */
private const val MAX_FILE_NAME_BYTES = 255

/**
 * [name], shortened to fit in [maxBytes] of UTF-8 if needed. The extension is kept, and the
 * name is cut between whole characters.
 */
internal fun fitFileName(name: String, maxBytes: Int = MAX_FILE_NAME_BYTES): String {
    if (name.toByteArray(Charsets.UTF_8).size <= maxBytes) return name
    val dot = name.lastIndexOf('.')
    val extension = if (dot > 0) name.substring(dot) else ""
    val extensionBytes = extension.toByteArray(Charsets.UTF_8).size
    // An extension too long to be one is shortened like the rest of the name.
    val (stem, suffix) = if (dot > 0 && extensionBytes <= 32) name.substring(0, dot) to extension else name to ""
    val room = maxBytes - suffix.toByteArray(Charsets.UTF_8).size
    val kept = StringBuilder()
    var used = 0
    var index = 0
    while (index < stem.length) {
        val codePoint = stem.codePointAt(index)
        val character = String(Character.toChars(codePoint))
        val bytes = character.toByteArray(Charsets.UTF_8).size
        if (used + bytes > room) break
        kept.append(character)
        used += bytes
        index += Character.charCount(codePoint)
    }
    return kept.toString().ifEmpty { "file" } + suffix
}

internal suspend fun finishAttachmentImport(displayName: String, resourceId: String, index: suspend () -> Unit): String {
    // An indexing failure must never turn a successful import into a failed attach.
    runCatching { index() }
    val label = displayName.substringBeforeLast('.').ifBlank { "Attachment" }
    return "![$label](holder://resource/$resourceId)"
}

private fun queryDisplayName(context: Context, uri: Uri): String? {
    val projection = arrayOf(OpenableColumns.DISPLAY_NAME)
    return context.contentResolver.query(uri, projection, null, null, null)?.use { cursor ->
        val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
        if (index >= 0 && cursor.moveToFirst()) cursor.getString(index) else null
    }
}
