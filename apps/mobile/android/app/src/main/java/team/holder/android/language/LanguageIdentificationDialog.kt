package team.holder.android.language

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.size
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import java.util.Locale
import kotlinx.coroutines.CancellationException

/** How an estimate reads: a prominent headline and an optional quieter line beneath it. */
internal data class LanguageSummary(val headline: String, val detail: String?)

internal fun summarizeLanguage(estimate: LanguageEstimate, locale: Locale = Locale.getDefault()): LanguageSummary {
    fun names(candidates: List<LanguageCandidate>) = candidates.map { languageDisplayName(it.languageTag, locale) }
    return when (estimate) {
        is LanguageEstimate.Confident -> LanguageSummary(
            languageDisplayName(estimate.language.languageTag, locale),
            names(estimate.alternatives).takeIf { it.isNotEmpty() }?.let { "Also possible: ${it.joinToString(", ")}" },
        )
        is LanguageEstimate.Uncertain -> LanguageSummary(
            "Not sure",
            names(estimate.candidates).takeIf { it.isNotEmpty() }?.let { "Possibly ${orList(it)}" }
                ?: "Holder couldn’t recognise a language in this text.",
        )
        LanguageEstimate.NoText -> LanguageSummary("No text", "There’s no text to identify.")
    }
}

private fun orList(items: List<String>): String =
    if (items.size == 1) items.single() else items.dropLast(1).joinToString(", ") + " or " + items.last()

// Shown with a Try again button, so it doesn't need to say so.
private val FAILED = LanguageSummary("Couldn’t identify the language", null)

/**
 * The summary for [text], null while ML Kit works. A new [attempt] runs it again. Callers check
 * ML Kit is allowed first.
 */
@Composable
private fun rememberLanguageSummary(text: String, attempt: Int): LanguageSummary? {
    val context = LocalContext.current.applicationContext
    var summary by remember(text, attempt) { mutableStateOf<LanguageSummary?>(null) }
    LaunchedEffect(text, attempt) {
        summary = try {
            summarizeLanguage(identifyLanguage(context, text))
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (_: Exception) {
            FAILED
        }
    }
    return summary
}

@Composable
private fun LanguageSummaryText(summary: LanguageSummary, headlineStyle: TextStyle) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        // Dialog bodies default to the muted colour; the answer is the point, so it gets full strength.
        Text(summary.headline, style = headlineStyle, color = MaterialTheme.colorScheme.onSurface)
        summary.detail?.let {
            Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

/** Identifies [text]'s language and shows the result. Callers check ML Kit is allowed first. */
@Composable
internal fun LanguageIdentificationDialog(text: String, onDismiss: () -> Unit) {
    var attempt by remember(text) { mutableIntStateOf(0) }
    val summary = rememberLanguageSummary(text, attempt)
    val failed = summary === FAILED
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Language") },
        text = {
            if (summary == null) CircularProgressIndicator()
            else LanguageSummaryText(summary, MaterialTheme.typography.headlineSmall)
        },
        confirmButton = {
            if (failed) TextButton(onClick = { attempt++ }) { Text("Try again") }
            else TextButton(onClick = onDismiss) { Text("OK") }
        },
        dismissButton = if (failed) ({ TextButton(onClick = onDismiss) { Text("Close") } }) else null,
    )
}

/**
 * An "Identify language" button that shows its answer in place, for text still being edited.
 * Editing the text afterwards brings the button back, since the answer was for the old text.
 */
@Composable
internal fun InlineLanguageIdentification(text: String) {
    var identified by remember { mutableStateOf<String?>(null) }
    var attempt by remember { mutableIntStateOf(0) }
    if (identified != text) {
        TextButton(enabled = text.isNotBlank(), onClick = { identified = text }) { Text("Identify language") }
        return
    }
    val summary = rememberLanguageSummary(text, attempt)
    when {
        summary == null -> CircularProgressIndicator(Modifier.size(24.dp))
        summary === FAILED -> Column {
            LanguageSummaryText(summary, MaterialTheme.typography.titleMedium)
            TextButton(onClick = { attempt++ }) { Text("Try again") }
        }
        else -> LanguageSummaryText(summary, MaterialTheme.typography.titleMedium)
    }
}
