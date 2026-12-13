package team.holder.android.ui.screens

import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import team.holder.android.OnDeviceMlKit
import team.holder.android.language.LanguageModelState
import team.holder.android.language.TranslationModels
import team.holder.android.language.languageDisplayName
import team.holder.android.language.orderTranslationLanguages

/** Settings → Languages → Translation: download and delete ML Kit translation models. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TranslationLanguagesScreen(onBack: () -> Unit) {
    val context = LocalContext.current.applicationContext
    val allowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    val downloaded by TranslationModels.downloaded.collectAsState()
    val changes by TranslationModels.changes.collectAsState()
    var loadFailed by remember { mutableStateOf(false) }
    var attempt by remember { mutableIntStateOf(0) }
    // The language waiting for an answer about mobile data.
    var asking by rememberSaveable { mutableStateOf<String?>(null) }

    LaunchedEffect(allowed, attempt) {
        if (allowed != true) return@LaunchedEffect
        loadFailed = try {
            TranslationModels.refresh(context)
            false
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (_: Exception) {
            true
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Translation") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        val padded = Modifier.padding(horizontal = 16.dp, vertical = 8.dp)
        LazyColumn(Modifier.fillMaxSize().padding(innerPadding)) {
            item {
                Text(
                    "Holder translates on your device with Google’s ML Kit. Each language is a download of " +
                        "about 30 MB from Google. English is built in.",
                    padded,
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
            val installed = downloaded
            when {
                allowed == false -> item {
                    Text("Strict Privacy turns off ML Kit, including translation.", padded)
                }
                loadFailed -> item {
                    ListItem(
                        content = { Text("Couldn’t read downloaded languages") },
                        trailingContent = { TextButton(onClick = { attempt++ }) { Text("Try again") } },
                    )
                }
                allowed == true && installed != null -> {
                    val names = TranslationModels.languages.associateWith { languageDisplayName(it) }
                    val ordered = orderTranslationLanguages(TranslationModels.languages, installed) { names.getValue(it) }
                    items(ordered, key = { it }) { language ->
                        LanguageRow(
                            name = names.getValue(language),
                            builtIn = language == TranslationModels.BUILT_IN,
                            state = changes[language]
                                ?: if (language in installed) LanguageModelState.Downloaded else LanguageModelState.NotDownloaded,
                            onDownload = {
                                if (TranslationModels.onMeteredNetwork(context)) {
                                    asking = language
                                } else {
                                    TranslationModels.download(context, language, allowMeteredNetwork = false)
                                }
                            },
                            onDelete = { TranslationModels.delete(context, language) },
                            onDismissFailure = { TranslationModels.dismissFailure(language) },
                        )
                    }
                }
            }
        }
    }

    asking?.let { language ->
        AlertDialog(
            onDismissRequest = { asking = null },
            title = { Text("Download over mobile data?") },
            text = {
                Text("${languageDisplayName(language)} is about 30 MB. Holder can wait for Wi-Fi instead.")
            },
            confirmButton = {
                TextButton(onClick = {
                    asking = null
                    TranslationModels.download(context, language, allowMeteredNetwork = true)
                }) { Text("Download now") }
            },
            dismissButton = {
                TextButton(onClick = {
                    asking = null
                    TranslationModels.download(context, language, allowMeteredNetwork = false)
                }) { Text("Wait for Wi-Fi") }
            },
        )
    }
}

@Composable
private fun LanguageRow(
    name: String,
    builtIn: Boolean,
    state: LanguageModelState,
    onDownload: () -> Unit,
    onDelete: () -> Unit,
    onDismissFailure: () -> Unit,
) {
    ListItem(
        content = { Text(name) },
        supportingContent = {
            val status = when (state) {
                LanguageModelState.NotDownloaded -> null
                LanguageModelState.WaitingForWifi -> "Waiting for Wi-Fi"
                LanguageModelState.Downloading -> "Downloading…"
                LanguageModelState.Deleting -> "Deleting…"
                LanguageModelState.Downloaded -> if (builtIn) "Built in" else "Downloaded"
                is LanguageModelState.Failed -> state.message
            }
            if (status != null) {
                val color = if (state is LanguageModelState.Failed) {
                    MaterialTheme.colorScheme.error
                } else {
                    MaterialTheme.colorScheme.onSurfaceVariant
                }
                Text(status, color = color)
            }
        },
        trailingContent = {
            when (state) {
                LanguageModelState.NotDownloaded -> TextButton(onClick = onDownload) { Text("Download") }
                LanguageModelState.Downloaded -> if (!builtIn) TextButton(onClick = onDelete) { Text("Delete") }
                is LanguageModelState.Failed -> TextButton(onClick = onDismissFailure) { Text("OK") }
                LanguageModelState.WaitingForWifi, LanguageModelState.Downloading, LanguageModelState.Deleting -> Unit
            }
        },
    )
}
