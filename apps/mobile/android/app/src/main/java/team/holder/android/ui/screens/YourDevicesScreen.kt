package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.HomeDevice
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.network.LocalNetworkAccess
import team.holder.android.ui.openUrlExternally

private const val GITHUB = "GitHub"
private const val GITHUB_ACCESS_URL = "https://github.com/settings/apps/authorizations"
private const val GITHUB_KEYS_URL = "https://github.com/settings/keys"

internal fun deviceTitle(device: HomeDevice): String = device.name.ifBlank { "A device without a name" }

internal fun aboutDevice(device: HomeDevice): String = when {
    device.thisDevice -> "This device"
    device.joinedAt == null -> "Didn't finish joining, but may be able to open your Home"
    else -> "Added " + DateTimeFormatter.ofPattern("d MMMM yyyy").withZone(ZoneId.systemDefault())
        .format(Instant.ofEpochSecond(device.addedAt))
}

/** The servers that [remotes] are on, each once, as people know them. */
internal fun serversOf(remotes: List<String>): List<String> = remotes.mapNotNull {
    val remote = it.trim()
    if (parseGitHubOwnerRepo(remote) != null) GITHUB else LocalNetworkAccess.hostOfGitRemote(remote)
}.distinct()

/** Taking a device off the list does none of this, so it comes first. The lost device can have projects
 * that this one doesn't, on servers nobody here knows of. */
internal fun howToRemove(device: HomeDevice, servers: List<String>): String {
    val keeps = "It keeps the cards it already has, and removing it here doesn't lock it out."
    if (servers.isEmpty()) return keeps
    val key = if (device.sshKey != null) "its key (below)" else "the key it uses"
    return "$keeps If you've lost it, also stop it from getting new cards:" + servers.joinToString("") {
        // Holder falls back on the key when GitHub refuses its sign-in.
        "\n\n• " + if (it == GITHUB) {
            "On GitHub, take away Holder's access. That signs out Holder on your other devices too. " +
                "If you ever added the lost device's SSH key there, delete it as well."
        } else {
            "On $it, delete $key from your account."
        }
    } + "\n\nDo the same on any other server that the lost device's projects use."
}

/** The devices that use the person's Home, with a way to take one off the list. */
@Composable
fun YourDevicesScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val snackbar = remember { SnackbarHostState() }
    var devices by remember { mutableStateOf<List<HomeDevice>?>(null) }
    var servers by remember { mutableStateOf<List<String>>(emptyList()) }
    var busy by remember { mutableStateOf(false) }
    var problem by remember { mutableStateOf<String?>(null) }
    var changes by remember { mutableIntStateOf(0) }

    /** Runs one change or reading of the list, and shows what it's like then. */
    suspend fun show(couldnt: String, action: () -> List<HomeDevice>): Boolean {
        busy = true
        changes++
        problem = null
        return try {
            devices = withContext(Dispatchers.IO) { action() }
            true
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            problem = "$couldnt: ${failure.message}"
            false
        } finally {
            busy = false
        }
    }
    LaunchedEffect(Unit) {
        servers = runCatching {
            withContext(Dispatchers.IO) { serversOf(HolderNative.listProjects().mapNotNull { it.gitRemoteUrl }) }
        }.getOrDefault(emptyList())
        show("Couldn't list your devices") { HolderNative.listHomeDevices() }
        // Devices come and go with Home's syncs. What is shown stays when the list can't be read.
        HolderNative.projectDataChanged.collect {
            val before = changes
            val now = runCatching { withContext(Dispatchers.IO) { HolderNative.listHomeDevices() } }.getOrNull()
            // Otherwise it may be from before a removal.
            if (now != null && before == changes && !busy) devices = now
        }
    }

    YourDevicesContent(
        devices = devices, servers = servers, busy = busy, problem = problem, snackbar = snackbar, onBack = onBack,
        onOpenUrl = { openUrlExternally(context, it) },
        onRemove = { device ->
            scope.launch {
                if (!show("Couldn't remove it") { HolderNative.removeHomeDevice(device.deviceId) }) return@launch
                val answer = snackbar.showSnackbar(
                    "“${deviceTitle(device)}” is off the list.", actionLabel = "Undo", duration = SnackbarDuration.Long,
                )
                if (answer == SnackbarResult.ActionPerformed) {
                    show("Couldn't put it back") { HolderNative.restoreHomeDevice(device.deviceId) }
                }
            }
        },
    )
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun YourDevicesContent(
    devices: List<HomeDevice>?,
    servers: List<String>,
    busy: Boolean,
    problem: String?,
    snackbar: SnackbarHostState,
    onBack: () -> Unit,
    onOpenUrl: (String) -> Unit,
    onRemove: (HomeDevice) -> Unit,
) {
    var removing by remember { mutableStateOf<HomeDevice?>(null) }
    removing?.let { device ->
        AlertDialog(
            onDismissRequest = { removing = null },
            title = { Text("Remove “${deviceTitle(device)}”?") },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text(howToRemove(device, servers))
                    device.sshKey?.takeIf { servers.isNotEmpty() }?.let {
                        SelectionContainer { Text(it, fontFamily = FontFamily.Monospace) }
                    }
                    if (GITHUB in servers) {
                        TextButton(onClick = { onOpenUrl(GITHUB_ACCESS_URL) }) { Text("Holder's Access on GitHub") }
                        TextButton(onClick = { onOpenUrl(GITHUB_KEYS_URL) }) { Text("SSH Keys on GitHub") }
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = { removing = null; onRemove(device) }) {
                    Text("Remove from List", color = MaterialTheme.colorScheme.error)
                }
            },
            dismissButton = { TextButton(onClick = { removing = null }) { Text("Cancel") } },
        )
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Your Devices") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
        snackbarHost = { SnackbarHost(snackbar) },
    ) { innerPadding ->
        Column(Modifier.fillMaxWidth().padding(innerPadding).verticalScroll(rememberScrollState())) {
            problem?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(16.dp)) }
            if (devices?.isEmpty() == true) {
                Text("Your devices are listed here once Home has synced.", modifier = Modifier.padding(16.dp))
            }
            devices?.forEach { device ->
                ListItem(
                    content = { Text(deviceTitle(device)) },
                    supportingContent = { Text(aboutDevice(device)) },
                    trailingContent = if (device.thisDevice) null else {
                        {
                            TextButton(
                                enabled = !busy, onClick = { removing = device },
                                modifier = Modifier.semantics { contentDescription = "Remove ${deviceTitle(device)}" },
                            ) { Text("Remove…") }
                        }
                    },
                )
            }
        }
    }
}
