package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.selection.selectable
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import team.holder.android.OnDeviceMlKit
import team.holder.android.language.LanguageDownloadPrompt
import team.holder.android.language.PrimaryLanguage
import team.holder.android.language.choosePrimaryLanguage
import team.holder.android.language.TranslationModels
import team.holder.android.language.languageDisplayName
import team.holder.android.language.rememberLanguageDownload
import team.holder.android.rememberOnDeviceMlKitLauncher

/** Settings → Languages: the Primary language, and the translation languages on this device. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LanguagesSettingsScreen(onBack: () -> Unit, onTranslationClick: () -> Unit) {
    val context = LocalContext.current.applicationContext
    val allowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    // Translation is an ML Kit feature: before the choice this asks once, then opens.
    val openTranslation = rememberOnDeviceMlKitLauncher { onTranslationClick() }
    val primary by remember(context) { PrimaryLanguage.flow(context) }.collectAsState(initial = null)
    var choosing by rememberSaveable { mutableStateOf(false) }
    val downloadLanguage = rememberLanguageDownload()
    val scope = rememberCoroutineScope()
    var offer by remember { mutableStateOf<Job?>(null) }
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Languages") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(Modifier.fillMaxWidth().padding(innerPadding)) {
            val off = allowed == false
            ListItem(
                content = { Text("Primary language") },
                supportingContent = {
                    Text(primary?.let { "${languageDisplayName(it)}. Holder translates attachments into it." } ?: "")
                },
                modifier = Modifier.fillMaxWidth().clickable(enabled = primary != null) { choosing = true },
            )
            ListItem(
                content = { Text("Translation") },
                supportingContent = {
                    Text(if (off) "Off under Strict Privacy" else "Download languages to translate on this device")
                },
                trailingContent = {
                    if (!off) Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null)
                },
                modifier = Modifier.fillMaxWidth().clickable(enabled = !off) { openTranslation(TRANSLATION) },
            )
        }
    }

    val current = primary
    if (choosing && current != null) {
        PrimaryLanguageDialog(
            selected = current,
            onSelect = { language ->
                choosing = false
                // A later choice replaces this one, so an earlier language is never offered.
                offer?.cancel()
                offer = scope.launch {
                    choosePrimaryLanguage(
                        language,
                        offerDownload = allowed == true,
                        save = { PrimaryLanguage.set(context, it) },
                        current = { PrimaryLanguage.get(context) },
                        installed = {
                            TranslationModels.refresh(context)
                            TranslationModels.downloaded.value.orEmpty()
                        },
                        request = downloadLanguage::request,
                    )
                }
            },
            onDismiss = { choosing = false },
        )
    }
    LanguageDownloadPrompt(downloadLanguage)
}

@Composable
private fun PrimaryLanguageDialog(selected: String, onSelect: (String) -> Unit, onDismiss: () -> Unit) {
    val languages = remember {
        TranslationModels.languages.map { it to languageDisplayName(it) }.sortedBy { it.second.lowercase() }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Primary language") },
        text = {
            LazyColumn(Modifier.heightIn(max = 480.dp)) {
                items(languages, key = { it.first }) { (language, name) ->
                    ListItem(
                        content = { Text(name) },
                        leadingContent = { RadioButton(selected = language == selected, onClick = null) },
                        modifier = Modifier.selectable(
                            selected = language == selected,
                            role = Role.RadioButton,
                            onClick = { onSelect(language) },
                        ),
                    )
                }
            }
        },
        confirmButton = {},
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

private const val TRANSLATION = "translation"
