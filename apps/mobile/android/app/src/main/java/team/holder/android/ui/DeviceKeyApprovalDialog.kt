package team.holder.android.ui

import android.content.ClipData
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.ClipEntry
import androidx.compose.ui.platform.LocalClipboard
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.git.DeviceKeyApproval
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult

/** Asks whether to add the device in an opened [request] file to the project it names, and
 * adds it as a deploy key on GitHub. When it can't be added here, says why and offers the key
 * to add on the Git host by hand. */
@Composable
fun DeviceKeyApprovalDialog(request: DeviceKeyRequest, onDismiss: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val clipboard = LocalClipboard.current
    val device = request.deviceName ?: "this device"
    var approval by remember(request) { mutableStateOf<DeviceKeyApproval?>(null) }
    var ownKey by remember(request) { mutableStateOf(false) }
    var working by remember(request) { mutableStateOf(false) }
    var outcome by remember(request) { mutableStateOf<String?>(null) }

    LaunchedEffect(request) {
        approval = runCatching {
            withContext(Dispatchers.IO) {
                DeviceKeyApproval.forRequest(request, HolderNative.listProjects()).also { found ->
                    if (found is DeviceKeyApproval.Add) {
                        val mine = GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(found.project.projectId))
                        ownKey = mine.trim().split(Regex("""\s+""")).take(2).joinToString(" ") == request.publicKeyLine
                    }
                }
            }
        }.getOrElse { DeviceKeyApproval.NotHere(request.repository.orEmpty()) }
    }

    val add = approval as? DeviceKeyApproval.Add
    AlertDialog(
        onDismissRequest = { if (!working) onDismiss() },
        title = { Text(if (add != null) "Add $device to ${add.project.name}?" else "Device key request") },
        text = {
            Column(modifier = Modifier.verticalScroll(rememberScrollState())) {
                val message = outcome ?: when (val found = approval) {
                    null -> null
                    is DeviceKeyApproval.Add -> if (ownKey) {
                        "That's this phone's own key for ${found.project.name}."
                    } else {
                        "It will be able to read and change ${found.owner}/${found.repo}, the repository " +
                            "${found.project.name} syncs with. Only add devices you trust."
                    }
                    DeviceKeyApproval.NoRepository ->
                        "This request doesn't name a GitHub repository. Add the key below to the project's " +
                            "repository on its Git host, as a deploy key with write access."
                    is DeviceKeyApproval.NotHere ->
                        "No project on this phone syncs with ${found.repository}. Its owner adds the device, " +
                            "from their Holder or on GitHub as a deploy key with write access."
                }
                if (message == null || working) {
                    CircularProgressIndicator(modifier = Modifier.padding(8.dp))
                } else {
                    Text(message)
                }
                if (add == null && approval != null && outcome == null) {
                    SelectionContainer {
                        Text(
                            request.publicKeyLine,
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(top = 8.dp),
                        )
                    }
                }
            }
        },
        confirmButton = {
            when {
                outcome != null -> TextButton(onClick = onDismiss) { Text("Done") }
                add != null && !ownKey -> TextButton(
                    enabled = !working,
                    onClick = {
                        working = true
                        scope.launch {
                            val result = runCatching {
                                withContext(Dispatchers.IO) {
                                    GitHubConnection.addOtherDeviceKey(context, add.project.projectId, add.owner, add.repo, request)
                                }
                            }
                            outcome = result.fold(
                                onSuccess = {
                                    when (it) {
                                        is GitHubResult.Success -> "Added $device to ${add.project.name}. It can sync now." +
                                            (it.value.error?.let { error -> " Couldn't record it in the project ($error)." } ?: "")
                                        is GitHubResult.Failure -> "Couldn't add $device: ${githubErrorMessage(it.error)}"
                                    }
                                },
                                onFailure = { "Couldn't add $device: ${it.message ?: it::class.java.simpleName}" },
                            )
                            working = false
                        }
                    },
                ) { Text("Add") }
                add == null && approval != null -> TextButton(onClick = {
                    scope.launch { clipboard.setClipEntry(ClipEntry(ClipData.newPlainText("Public key", request.publicKeyLine))) }
                }) { Text("Copy key") }
            }
        },
        dismissButton = {
            if (outcome == null) TextButton(enabled = !working, onClick = onDismiss) { Text("Cancel") }
        },
    )
}
