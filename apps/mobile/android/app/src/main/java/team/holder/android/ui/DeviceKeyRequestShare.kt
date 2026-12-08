package team.holder.android.ui

import android.content.Context
import android.os.Build
import android.provider.Settings
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.DeviceRequest
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.shareFile

/** The name the user gave this phone in Settings, or its model. */
fun deviceName(context: Context): String =
    Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() }
        ?: Build.MODEL

/** Sends this device's key for [projectId], through the share sheet, to whoever can add it to
 * the repository: as a Holder Message their Holder opens, with the request as plain text beside
 * it for anyone adding it by hand. [ownerRepo] is the project's GitHub repository, when it has one. */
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
    val message = withContext(Dispatchers.IO) {
        HolderNative.writeDeviceRequestMessage(
            DeviceRequest(request.publicKeyLine, request.deviceName, request.repository),
            projectId,
            projectName,
        )
    }
    shareFile(
        context,
        fileName = message.fileName,
        content = message.message,
        chooserTitle = "Send device key request",
        subject = "Holder device key request for $projectName",
        text = request.toText(),
    )
}
