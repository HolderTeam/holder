package team.holder.android.language

import android.content.Context
import com.google.mlkit.nl.translate.TranslateLanguage
import com.google.mlkit.nl.translate.Translation
import com.google.mlkit.nl.translate.TranslatorOptions
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.tasks.await
import kotlinx.coroutines.withContext
import team.holder.android.OnDeviceMlKit
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.TranslationPage
import team.holder.android.contract.TranslationProvenance

/** Recorded with each translation. Keep in step with mlkitTranslate in libs.versions.toml. */
internal val ML_KIT_TRANSLATION = TranslationProvenance(processor = "ML Kit Translation", processorVersion = "17.0.3")

/** The languages that must be downloaded before translating, empty when ready. */
internal class LanguagesMissing(val languages: List<String>) : IllegalStateException("Download ${languages.joinToString()} first")

/** ML Kit's code for [languageTag], or null when ML Kit can't translate it. */
internal fun translatableLanguage(languageTag: String): String? = TranslateLanguage.fromLanguageTag(languageTag)

/**
 * Translates every page from [source] to [target] on the device, in order, including empty
 * pages. Wrapped prose lines are joined first, as on the desktop; other line breaks are kept.
 * Fails with [LanguagesMissing] until both languages are downloaded.
 */
internal suspend fun translatePages(
    context: Context,
    pages: List<ExtractionPage>,
    source: String,
    target: String,
    onPageDone: (done: Int) -> Unit = {},
): List<TranslationPage> = withContext(Dispatchers.Default) {
    OnDeviceMlKit.use(context) {
        TranslationModels.refresh(context)
        val installed = TranslationModels.downloaded.value.orEmpty()
        val missing = listOf(source, target).distinct().filter { it !in installed }
        if (missing.isNotEmpty()) throw LanguagesMissing(missing)
        val translator = Translation.getClient(
            TranslatorOptions.Builder().setSourceLanguage(source).setTargetLanguage(target).build(),
        )
        try {
            pages.mapIndexed { index, page ->
                val text = reflowProse(page.text, source) ?: page.text
                val translated = translateLines(text) { line -> translator.translate(line).await() }
                onPageDone(index + 1)
                TranslationPage(page.pageNumber, translated)
            }
        } finally {
            translator.close()
        }
    }
}

/**
 * Translates each line of [text] on its own and puts the line breaks back. Blank lines and
 * leading indentation stay as they were.
 */
internal suspend fun translateLines(text: String, translate: suspend (String) -> String): String {
    val out = StringBuilder(text.length)
    var start = 0
    while (start <= text.length) {
        val end = text.indexOf('\n', start).let { if (it < 0) text.length else it }
        val line = text.substring(start, end).removeSuffix("\r")
        val ending = text.substring(start + line.length, minOf(end + 1, text.length))
        val indent = line.takeWhile { it == ' ' || it == '\t' }
        val body = line.substring(indent.length).trimEnd()
        kotlin.coroutines.coroutineContext.ensureActive()
        out.append(indent).append(if (body.isEmpty()) "" else translate(body)).append(ending)
        start = end + 1
    }
    return out.toString()
}
