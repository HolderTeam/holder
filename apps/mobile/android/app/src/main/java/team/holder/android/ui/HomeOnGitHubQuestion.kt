package team.holder.android.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import team.holder.android.git.github.HomeOnGitHub
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.time.format.FormatStyle

/** Asked before this phone's Home gets a repository of its own, when GitHub has one from another device already. It can't be
 * told whether the person still uses that one, so they decide. */
@Composable
fun HomeOnGitHubQuestion(
    found: HomeOnGitHub,
    onUseIt: () -> Unit,
    onRecoveryFile: () -> Unit,
    onStartNew: () -> Unit,
    onDismiss: () -> Unit,
) {
    val wide = Modifier.fillMaxWidth()
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("You have used Holder before") },
        text = { Text(whatIsOnGitHub(found)) },
        confirmButton = {
            Column(wide.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Button(onClick = onUseIt, modifier = wide) { Text("Bring My Cards Here") }
                TextButton(onClick = onRecoveryFile, modifier = wide) { Text("I Only Have a Recovery File") }
                TextButton(onClick = onStartNew, modifier = wide) { Text("Start as New") }
            }
        },
    )
}

internal fun whatIsOnGitHub(found: HomeOnGitHub, zone: ZoneId = ZoneId.systemDefault()): String {
    val changed = found.lastChanged?.atZone(zone)?.format(DateTimeFormatter.ofLocalizedDate(FormatStyle.LONG))
    val last = if (changed != null) ", last changed on $changed" else ""
    return "There is a Home from another device on your GitHub account$last. If you still use that device, your cards can " +
        "come to this phone. What you've written here is kept, and moves in with them."
}
