package team.holder.android.ui.screens

import android.content.ClipData
import android.content.ClipDescription
import android.os.PersistableBundle
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.isImeVisible
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedSecureTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.ClipEntry
import androidx.compose.ui.platform.LocalClipboard
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.R
import team.holder.android.contract.RecoveryTokenExportRequestPurpose
import team.holder.android.shareFile
import team.holder.android.ui.Output

@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun ProjectRecoveryKeyScreen(projectId: String, onBack: () -> Unit) {
    ProjectPage(projectId, "Export recovery key", onBack) { project, output ->
        if (project.privacyMode != "encrypted_git") {
            Text("This project has no encryption key to export.")
            return@ProjectPage
        }

        val context = LocalContext.current
        val clipboard = LocalClipboard.current
        val keyboard = LocalSoftwareKeyboardController.current
        val scope = rememberCoroutineScope()
        val password = remember(projectId) { TextFieldState() }
        val exportButtonView = remember { BringIntoViewRequester() }
        val exportedTokenView = remember { BringIntoViewRequester() }
        var exportedToken by remember(projectId) { mutableStateOf<String?>(null) }
        var passwordFocused by remember { mutableStateOf(false) }
        var exporting by remember { mutableStateOf(false) }

        fun exportKey() {
            val pin = password.text.toString()
            if (exporting || pin.isBlank()) return
            exporting = true
            exportedToken = null
            scope.launch {
                try {
                    exportedToken = withContext(Dispatchers.IO) { HolderNative.exportRecoveryToken(projectId, pin, RecoveryTokenExportRequestPurpose.RECOVER) }.recoveryToken
                    keyboard?.hide()
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (failure: Exception) {
                    output.add("Export", Output.needsYou("Couldn't export the recovery key.", failure.message))
                } finally {
                    exporting = false
                }
            }
        }

        Text(
            "This key unlocks ${project.name} on another device. Keep a copy of the project data as well as the key and password.",
        )
        val keyboardUp = WindowInsets.isImeVisible
        LaunchedEffect(keyboardUp, passwordFocused, password.text) {
            if (keyboardUp && passwordFocused) exportButtonView.bringIntoView()
        }
        OutlinedSecureTextField(
            state = password,
            label = { Text("Password") },
            supportingText = {
                Text(
                    "Longer passwords are harder to guess. A few unrelated words are better than a short number. " +
                        "Keep the password separate from the file.",
                )
            },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Done),
            onKeyboardAction = { exportKey() },
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp).onFocusChanged { passwordFocused = it.isFocused },
        )
        Button(
            enabled = !exporting && password.text.isNotBlank(),
            modifier = Modifier.padding(top = 8.dp).bringIntoViewRequester(exportButtonView),
            onClick = ::exportKey,
        ) { Text(if (exporting) "Exporting…" else "Export recovery key") }

        exportedToken?.let { token ->
            LaunchedEffect(token) { exportedTokenView.bringIntoView() }
            Row(modifier = Modifier.fillMaxWidth().padding(top = 8.dp).bringIntoViewRequester(exportedTokenView)) {
                val keyStyle = MaterialTheme.typography.bodySmall
                val eightLines = with(LocalDensity.current) { (keyStyle.lineHeight * 8).toDp() }
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .border(1.dp, MaterialTheme.colorScheme.outlineVariant, MaterialTheme.shapes.small)
                        .padding(8.dp)
                        .heightIn(max = eightLines)
                        .verticalScroll(rememberScrollState()),
                ) {
                    Text(token, style = keyStyle)
                }
                IconButton(onClick = {
                    val clip = ClipData.newPlainText("Recovery key", token)
                    clip.description.extras = PersistableBundle().apply {
                        putBoolean(ClipDescription.EXTRA_IS_SENSITIVE, true)
                    }
                    scope.launch { clipboard.setClipEntry(ClipEntry(clip)) }
                }) {
                    Icon(painterResource(R.drawable.ic_copy), contentDescription = "Copy recovery key")
                }
            }
            Button(
                modifier = Modifier.padding(top = 8.dp),
                onClick = {
                    runCatching {
                        shareFile(
                            context,
                            fileName = "${project.name}-recovery.holder",
                            content = token,
                            chooserTitle = "Send recovery key",
                            subject = "Holder recovery key for ${project.name}",
                            text = "Open the attached file with Holder. I'll give you the password separately.",
                        )
                    }.onFailure { output.add("Send as file", Output.needsYou("Couldn't share the recovery key.", it.message)) }
                },
            ) { Text("Send as file") }
        }
    }
}
