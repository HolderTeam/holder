package team.holder.android.ui

import android.content.Context
import android.os.Build
import android.provider.Settings
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.shareFile

/** The name the user gave this phone in Settings, or its model. */
fun deviceName(context: Context): String =
    Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() }
        ?: Build.MODEL

/** Sends this device's key for [projectId], through the share sheet, to whoever can add it to
 * the repository: as a file their Holder opens, with the same text as the message for anyone
 * adding it by hand. [ownerRepo] is the project's GitHub repository, when it has one. */
suspend fun shareDeviceKeyRequest(
    context: Context,
    projectId: String,
    projectName: String,
    ownerRepo: Pair<String, String>?,
) {
    val keyLine = withContext(Dispatchers.IO) {
        GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(projectId))
    }
    val request = DeviceKeyRequest(
        publicKeyLine = keyLine.trim().split(Regex("""\s+""")).take(2).joinToString(" "),
        deviceName = deviceName(context),
        repository = ownerRepo?.let { (owner, repo) -> "$owner/$repo" },
    )
    shareFile(
        context,
        fileName = request.fileName(projectName),
        content = request.toText(),
        chooserTitle = "Send device key request",
        subject = "Holder device key request for $projectName",
        text = request.toText(),
    )
}
