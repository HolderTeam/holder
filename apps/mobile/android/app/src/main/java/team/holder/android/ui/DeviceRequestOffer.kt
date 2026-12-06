package team.holder.android.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity
import team.holder.android.git.github.DeviceRequestState
import team.holder.android.git.github.DeviceRequestStore
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.ui.screens.offersRegisterDevice
import team.holder.android.ui.screens.syncErrorKind

private const val REQUEST_CHECK_INTERVAL_MS = 30_000L

/** What syncing showed after a request was closed as added. */
enum class AddedCheck {
    Synced,

    /** GitHub still refused this device: the key wasn't added. */
    Refused,

    /** Sync failed for another reason, such as no connection: not known yet. */
    Unconfirmed,
}

/** Reads a sync attempt after a request was closed as added: refused only when GitHub refused
 * the device, never for a lost connection. */
fun addedCheck(succeeded: Boolean, error: String?): AddedCheck = when {
    succeeded -> AddedCheck.Synced
    error != null && syncErrorKind(error).offersRegisterDevice -> AddedCheck.Refused
    else -> AddedCheck.Unconfirmed
}

/** For a device whose GitHub account can't add it to [owner]/[repo]: asks the owner through an
 * issue on the repository once the account can push there, or points to the invitation on
 * GitHub when the repository isn't visible yet. Shows how an earlier request stands. */
@Composable
fun DeviceRequestOffer(
    projectId: String,
    owner: String,
    repo: String,
    access: RepositoryAccess?,
    /** Syncs once the request is closed as added (see [addedCheck]). Only a sync proves the
     * owner added the key: an issue's author can close it as completed too. */
    onAdded: suspend () -> AddedCheck = { AddedCheck.Synced },
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val repository = "$owner/$repo"
    var number by remember(projectId, repository) { mutableStateOf(DeviceRequestStore.issueNumber(context, projectId, repository)) }
    var state by remember(projectId, repository) { mutableStateOf<DeviceRequestState?>(null) }
    var busy by remember(projectId, repository) { mutableStateOf(false) }
    var message by remember(projectId, repository) { mutableStateOf<String?>(null) }
    // How syncing went once the request was closed as added; null while checking.
    var check by remember(projectId, repository) { mutableStateOf<AddedCheck?>(null) }
    var checkRun by remember(projectId, repository) { mutableStateOf(0) }
    // Asked again on return to Holder, as someone sent to accept an invitation comes back.
    var currentAccess by remember(projectId, access) { mutableStateOf(access) }
    suspend fun checkAccess() {
        (GitHubConnection.repositoryAccess(context, owner, repo) as? GitHubResult.Success)?.value?.let { currentAccess = it }
    }
    val lifecycleOwner = LocalLifecycleOwner.current
    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_RESUME && currentAccess == RepositoryAccess.NotVisible) scope.launch { checkAccess() }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }
    // Checked again while waiting, so the device syncs once the owner adds it.
    LaunchedEffect(projectId, repository, number, checkRun) {
        state = null
        check = null
        val filed = number ?: return@LaunchedEffect
        while (true) {
            state = (GitHubConnection.deviceRequestState(context, owner, repo, filed) as? GitHubResult.Success)?.value ?: state
            if (state == DeviceRequestState.Added) {
                check = onAdded()
                // Confirmed: nothing left to wait for, so the Sync screen stops showing it.
                if (check == AddedCheck.Synced) DeviceRequestStore.set(context, projectId, repository, null)
                break
            }
            if (state == DeviceRequestState.Declined) break
            delay(REQUEST_CHECK_INTERVAL_MS)
        }
    }

    Column {
        val filed = number
        when {
            filed != null -> {
                Text(
                    when (state) {
                        DeviceRequestState.Waiting, null -> "This device's request (#$filed) is waiting for $owner to add it."
                        DeviceRequestState.Added -> when (check) {
                            null -> "Request #$filed was closed. Checking that this device can sync…"
                            AddedCheck.Refused -> "Request #$filed was closed, but GitHub still refuses this device, so it wasn't added."
                            AddedCheck.Unconfirmed -> "Request #$filed was closed as added, but Holder couldn't reach GitHub to confirm."
                            AddedCheck.Synced -> "$owner added this device. It can sync now."
                        }
                        DeviceRequestState.Declined -> "$owner declined this device's request."
                    },
                    modifier = Modifier.padding(top = 8.dp),
                )
                if (state == DeviceRequestState.Declined || check == AddedCheck.Refused) {
                    TextButton(onClick = {
                        DeviceRequestStore.set(context, projectId, repository, null)
                        number = null
                    }) { Text("Ask again") }
                }
                if (check == AddedCheck.Unconfirmed) {
                    TextButton(onClick = { checkRun++ }) { Text("Retry") }
                }
            }
            currentAccess == RepositoryAccess.Write -> {
                Text(
                    "You can push to $owner/$repo, but only $owner can add devices. Ask them here: their " +
                        "Holder finds the request on GitHub.",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 8.dp),
                )
                Button(
                    enabled = !busy,
                    modifier = Modifier.padding(top = 4.dp),
                    onClick = {
                        busy = true
                        message = null
                        scope.launch {
                            val result = runCatching {
                                withContext(Dispatchers.IO) {
                                    val key = GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(projectId))
                                    val request = DeviceKeyRequest(
                                        publicKeyLine = key.trim().split(Regex("""\s+""")).take(2).joinToString(" "),
                                        deviceName = deviceName(context),
                                        repository = "$owner/$repo",
                                    )
                                    GitHubConnection.fileDeviceRequest(context, owner, repo, request)
                                }
                            }
                            when (val filedResult = result.getOrNull()) {
                                is GitHubResult.Success -> {
                                    DeviceRequestStore.set(context, projectId, repository, filedResult.value)
                                    number = filedResult.value
                                }
                                is GitHubResult.Failure -> message = "Couldn't ask $owner: ${githubErrorMessage(filedResult.error)}"
                                null -> message = "Couldn't ask $owner: ${result.exceptionOrNull()?.message}"
                            }
                            busy = false
                        }
                    },
                ) { Text("Ask $owner to add this device") }
            }
            currentAccess == RepositoryAccess.NotVisible -> {
                Text(
                    "If $owner invited you to the repository, accept the invitation on GitHub, then come back " +
                        "here to ask them to add this device.",
                    style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 8.dp),
                )
                Row {
                    TextButton(onClick = { openUrlExternally(context, "https://github.com/$owner/$repo/invitations") }) {
                        Text("Open the invitation on GitHub")
                    }
                    TextButton(onClick = { scope.launch { checkAccess() } }) { Text("Check again") }
                }
            }
        }
        message?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 4.dp)) }
    }
}
