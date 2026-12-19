package team.holder.android.language

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.NewTranslation
import team.holder.android.contract.PinnedExtraction
import team.holder.android.contract.Translation
import team.holder.android.contract.TranslationPage

private sealed interface Step {
    data object Preparing : Step
    data object Choosing : Step
    data class Translating(val done: Int, val total: Int) : Step
    data class Preview(val pages: List<TranslationPage>) : Step
    data object Saving : Step
    data class Failed(val message: String) : Step
}

/**
 * Translates a PDF's saved text on the device. It pins the current text, suggests the source
 * language from it, translates every page into the chosen language, and saves only after the
 * user has seen the result. [onSaved] receives the new translation.
 */
@Composable
internal fun PdfTranslationDialog(
    projectId: String,
    extractionId: String,
    onDismiss: () -> Unit,
    onSaved: (Translation) -> Unit,
) {
    val context = LocalContext.current.applicationContext
    val scope = rememberCoroutineScope()
    var pinned by remember { mutableStateOf<PinnedExtraction?>(null) }
    var step by remember { mutableStateOf<Step>(Step.Preparing) }
    var source by rememberSaveable { mutableStateOf<String?>(null) }
    // The Primary language until the user picks another.
    var target by rememberSaveable { mutableStateOf<String?>(null) }
    var attempt by remember { mutableIntStateOf(0) }
    var work by remember { mutableStateOf<Job?>(null) }
    val downloaded by TranslationModels.downloaded.collectAsState()
    val changes by TranslationModels.changes.collectAsState()
    val downloadLanguage = rememberLanguageDownload()

    LaunchedEffect(attempt) {
        step = Step.Preparing
        step = try {
            val text = withContext(Dispatchers.IO) { HolderNative.pinExtraction(projectId, extractionId) }
            pinned = text
            TranslationModels.refresh(context)
            if (target == null) target = PrimaryLanguage.get(context)
            if (source == null) source = suggestedSource(context, text)
            if (text.pages.all { it.text.isBlank() }) Step.Failed("This PDF has no saved text to translate.") else Step.Choosing
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (_: Exception) {
            Step.Failed("Couldn’t read the PDF’s saved text.")
        }
    }

    fun translate() {
        val text = pinned ?: return
        val from = source ?: return
        val into = target ?: return
        work = scope.launch {
            step = Step.Translating(0, text.pages.size)
            step = try {
                Step.Preview(
                    translatePages(context, text.pages, from, into) { done ->
                        step = Step.Translating(done, text.pages.size)
                    },
                )
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: LanguagesMissing) {
                Step.Choosing
            } catch (_: Exception) {
                Step.Failed("Couldn’t translate this PDF.")
            }
        }
    }

    fun save(pages: List<TranslationPage>) {
        val text = pinned ?: return
        val into = target ?: return
        step = Step.Saving
        scope.launch {
            try {
                val saved = withContext(Dispatchers.IO) {
                    HolderNative.createTranslation(
                        projectId,
                        NewTranslation(
                            text.source, into, pages, ML_KIT_TRANSLATION.copy(sourceLanguage = source),
                            title = translateDocumentTitle(context, text.title, into),
                            sourceTitle = text.title,
                        ),
                    )
                }
                onSaved(saved)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                step = Step.Failed("Couldn’t save the translation.")
            }
        }
    }

    val current = step
    AlertDialog(
        onDismissRequest = { if (current !is Step.Saving) onDismiss() },
        title = { Text(if (current is Step.Preview) "Translation" else "Translate PDF") },
        text = {
            when (current) {
                Step.Preparing, Step.Saving -> LinearProgressIndicator(Modifier.fillMaxWidth())
                is Step.Failed -> Text(current.message)
                is Step.Translating -> Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text("Translating page ${minOf(current.done + 1, current.total)} of ${current.total}…")
                    LinearProgressIndicator(
                        progress = { if (current.total == 0) 0f else current.done.toFloat() / current.total },
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                Step.Choosing -> {
                    val installed = downloaded.orEmpty()
                    val missing = listOfNotNull(source, target).distinct().filter { it !in installed }
                    Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                        LanguagePicker("From", source, installed) { source = it }
                        LanguagePicker("To", target, installed) { target = it }
                        if (source == null) {
                            Text("Holder couldn’t tell the language. Choose it above.", style = MaterialTheme.typography.bodySmall)
                        }
                        if (source != null && source == target) {
                            Text(
                                "This text is in ${languageDisplayName(source!!)}. Choose another language to translate into.",
                                style = MaterialTheme.typography.bodySmall,
                            )
                        }
                        for (language in missing) {
                            MissingLanguage(language, changes[language]) { downloadLanguage.request(language) }
                        }
                    }
                }
                is Step.Preview -> Column(
                    Modifier.heightIn(max = 480.dp).verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    TranslatedByGoogleBadge()
                    for (page in current.pages) {
                        Text("Page ${page.sourcePageNumber}", style = MaterialTheme.typography.titleSmall)
                        Text(page.text.ifBlank { "No text on this page" })
                    }
                }
            }
        },
        confirmButton = {
            when (current) {
                Step.Choosing -> {
                    val installed = downloaded.orEmpty()
                    val ready = source != null && source != target && source in installed && target in installed
                    TextButton(onClick = ::translate, enabled = ready) { Text("Translate") }
                }
                is Step.Preview -> TextButton(onClick = { save(current.pages) }) { Text("Save") }
                is Step.Failed -> TextButton(onClick = { attempt++ }) { Text("Try again") }
                else -> Unit
            }
        },
        dismissButton = {
            when (current) {
                Step.Saving -> Unit
                is Step.Translating -> TextButton(onClick = {
                    work?.cancel()
                    step = Step.Choosing
                }) { Text("Stop") }
                is Step.Preview -> TextButton(onClick = onDismiss) { Text("Discard") }
                else -> TextButton(onClick = onDismiss) { Text("Cancel") }
            }
        },
    )
    LanguageDownloadPrompt(downloadLanguage)
}

private suspend fun suggestedSource(context: android.content.Context, text: PinnedExtraction): String? {
    val sample = text.pages.joinToString("\n") { it.text }
    return detectedSource(runCatching { identifyLanguage(context, sample) }.getOrNull())
}

/**
 * The language to suggest as From. It is kept even when it is the target, so the dialog can say
 * the text is already in that language rather than that it couldn't tell.
 */
internal fun detectedSource(estimate: LanguageEstimate?): String? {
    val tag = (estimate as? LanguageEstimate.Confident)?.language?.languageTag ?: return null
    return translatableLanguage(tag)
}

@Composable
private fun LanguagePicker(label: String, selected: String?, installed: Set<String>, onSelect: (String) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    val names = remember { TranslationModels.languages.associateWith { languageDisplayName(it) } }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, modifier = Modifier.padding(end = 12.dp).weight(0.3f))
        Box(Modifier.weight(0.7f)) {
            OutlinedButton(onClick = { expanded = true }, modifier = Modifier.fillMaxWidth()) {
                Text(selected?.let { names[it] ?: it } ?: "Choose")
            }
            DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
                for (language in orderTranslationLanguages(TranslationModels.languages, installed) { names.getValue(it) }) {
                    DropdownMenuItem(
                        text = { Text(names.getValue(language)) },
                        trailingIcon = if (language in installed) {
                            { Text("Downloaded", style = MaterialTheme.typography.labelSmall) }
                        } else {
                            null
                        },
                        onClick = {
                            expanded = false
                            onSelect(language)
                        },
                    )
                }
            }
        }
    }
}

@Composable
private fun MissingLanguage(language: String, state: LanguageModelState?, onDownload: () -> Unit) {
    val name = languageDisplayName(language)
    Row(verticalAlignment = Alignment.CenterVertically) {
        val message = when (state) {
            LanguageModelState.WaitingForWifi -> "$name will download on Wi-Fi."
            LanguageModelState.Downloading -> "Downloading $name…"
            is LanguageModelState.Failed -> state.message
            else -> "$name needs a download of about 30 MB."
        }
        Text(message, modifier = Modifier.weight(1f), style = MaterialTheme.typography.bodySmall)
        if (state == null || state is LanguageModelState.Failed) TextButton(onClick = onDownload) { Text("Download") }
    }
}
