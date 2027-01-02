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
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

/** Asked before this phone's Home first syncs, so that it goes to the Home on the person's other devices
 * at once, and doesn't get a repository of its own first. [onStartNew] carries on with the sync. */
@Composable
fun FirstTimeQuestion(
    onStartNew: () -> Unit,
    onOtherDevice: () -> Unit,
    onRecoveryFile: () -> Unit,
    onDismiss: () -> Unit,
) {
    var usedBefore by rememberSaveable { mutableStateOf(false) }
    val wide = Modifier.fillMaxWidth()
    AlertDialog(
        onDismissRequest = onDismiss,
        title = {
            Text(
                if (usedBefore) {
                    "Do you use Holder on another device, such as your computer, laptop or another phone?"
                } else {
                    "Is this the first time you have used Holder?"
                },
            )
        },
        text = if (usedBefore) ({ Text("If so, your cards can come to this phone.") }) else null,
        confirmButton = {
            Column(wide.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                if (usedBefore) {
                    Button(onClick = onOtherDevice, modifier = wide) { Text("Yes") }
                    TextButton(onClick = onRecoveryFile, modifier = wide) { Text("No, but I Have a Recovery File") }
                    TextButton(onClick = onStartNew, modifier = wide) { Text("No, Start as New") }
                } else {
                    Button(onClick = onStartNew, modifier = wide) { Text("Yes") }
                    TextButton(onClick = { usedBefore = true }, modifier = wide) { Text("No") }
                }
            }
        },
    )
}
