package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import team.holder.android.GitTestRemoteResult
import team.holder.android.contract.GitServerKey

/** A Git server this phone can't vouch for, as it showed itself: new to this phone, or [changed]
 * from the one it knows. */
data class UntrustedServer(val key: GitServerKey, val changed: Boolean)

/** The server the person has to decide about, or null when that isn't what stopped the test. */
internal fun untrustedServer(result: GitTestRemoteResult): UntrustedServer? =
    result.server?.let { UntrustedServer(it, changed = result.status == "server_changed") }

/** The server's name, with its port when it isn't SSH's own. */
internal fun serverName(key: GitServerKey): String = when {
    key.port == 22 -> key.host
    ':' in key.host -> "[${key.host}]:${key.port}"
    else -> "${key.host}:${key.port}"
}

/** Shows a server's fingerprint and asks whether to trust it. Only the button trusts it: nothing
 * else does, and dismissing leaves the phone as it was. */
@Composable
internal fun TrustServerDialog(server: UntrustedServer, onTrust: () -> Unit, onDismiss: () -> Unit) {
    val name = serverName(server.key)
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (server.changed) "This server's key has changed" else "Trust this server?") },
        text = {
            Column(modifier = Modifier.verticalScroll(rememberScrollState())) {
                Text(
                    if (server.changed) {
                        "$name has a different key from the one this phone knows it by, so Holder didn't connect. " +
                            "Someone may be pretending to be it. Its key is now:"
                    } else {
                        "This phone hasn't connected to $name before. The server's key is:"
                    },
                )
                SelectionContainer {
                    Text(
                        server.key.fingerprint,
                        style = MaterialTheme.typography.bodyMedium,
                        fontFamily = FontFamily.Monospace,
                        modifier = Modifier.padding(vertical = 12.dp),
                    )
                }
                Text(
                    if (server.key.trustedElsewhere) {
                        "You've already trusted this same key on another of your devices."
                    } else if (server.changed) {
                        "Trust it only if whoever runs the server says they changed its key, and gives you this same one."
                    } else {
                        "If that matches what the server's own page or its owner says, trust it. You're only asked once."
                    },
                )
            }
        },
        confirmButton = {
            TextButton(onClick = onTrust) {
                if (server.changed) Text("Trust the new key", color = MaterialTheme.colorScheme.error) else Text("Trust")
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}
