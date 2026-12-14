package team.holder.android.language

import android.content.Context
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext

/**
 * Downloads translation languages. On Wi-Fi a download starts at once. On mobile data
 * [LanguageDownloadPrompt] first asks whether to download now or wait for Wi-Fi. Every place
 * that offers a language download uses this, so the choice is always the same.
 */
internal class LanguageDownload(private val context: Context, private val asking: MutableState<String?>) {
    fun request(language: String) {
        if (TranslationModels.onMeteredNetwork(context)) {
            asking.value = language
        } else {
            TranslationModels.download(context, language, allowMeteredNetwork = false)
        }
    }

    internal fun answer(downloadNow: Boolean) {
        val language = asking.value ?: return
        asking.value = null
        TranslationModels.download(context, language, allowMeteredNetwork = downloadNow)
    }

    internal fun dismiss() {
        asking.value = null
    }

    internal val pending: String? get() = asking.value
}

@Composable
internal fun rememberLanguageDownload(): LanguageDownload {
    val context = LocalContext.current.applicationContext
    // The language waiting for an answer about mobile data.
    val asking = rememberSaveable { mutableStateOf<String?>(null) }
    return remember(context, asking) { LanguageDownload(context, asking) }
}

/** The mobile-data question. Place it after the screen's other dialogs so it shows on top. */
@Composable
internal fun LanguageDownloadPrompt(download: LanguageDownload) {
    val language = download.pending ?: return
    AlertDialog(
        onDismissRequest = download::dismiss,
        title = { Text("Download over mobile data?") },
        text = { Text("${languageDisplayName(language)} is about 30 MB. Holder can wait for Wi-Fi instead.") },
        confirmButton = { TextButton(onClick = { download.answer(downloadNow = true) }) { Text("Download now") } },
        dismissButton = { TextButton(onClick = { download.answer(downloadNow = false) }) { Text("Wait for Wi-Fi") } },
    )
}
