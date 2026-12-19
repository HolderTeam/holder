package team.holder.android.resource

import android.content.Context
import android.content.SharedPreferences
import androidx.work.CoroutineWorker
import androidx.work.ExistingWorkPolicy
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import androidx.work.workDataOf
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.callbackFlow
import kotlinx.coroutines.withContext
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.OnDeviceMlKit
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.NewTranslation
import team.holder.android.contract.NotFoundException
import team.holder.android.contract.TranslationPage
import team.holder.android.language.LanguageEstimate
import team.holder.android.language.ML_KIT_TRANSLATION
import team.holder.android.language.PrimaryLanguage
import team.holder.android.language.TranslationModels
import team.holder.android.language.identifyLanguage
import team.holder.android.language.translatableLanguage
import team.holder.android.language.translatePages
import team.holder.android.language.translateDocumentTitle

/**
 * Which language each page is in. [pages] holds each page's source language, or null for a page
 * to keep as it is: blank, or already in the target. [source] is the language of most of the
 * text that needs translating.
 */
internal data class PageLanguages(val source: String, val pages: List<String?>)

/**
 * Plans a translation into [target] from each page's [identified] language. A page whose
 * language wasn't identified takes the language of most of the document. Null when nothing
 * needs translating.
 */
internal fun planPageLanguages(texts: List<String>, identified: List<String?>, target: String): PageLanguages? {
    val characters = mutableMapOf<String, Int>()
    texts.forEachIndexed { index, text ->
        val language = identified[index] ?: return@forEachIndexed
        if (text.isNotBlank()) characters[language] = (characters[language] ?: 0) + text.length
    }
    val document = characters.maxByOrNull { it.value }?.key ?: return null
    val pages = texts.mapIndexed { index, text ->
        if (text.isBlank()) null else (identified[index] ?: document).takeIf { it != target }
    }
    val toTranslate = mutableMapOf<String, Int>()
    pages.forEachIndexed { index, language ->
        if (language != null) toTranslate[language] = (toTranslate[language] ?: 0) + texts[index].length
    }
    val source = toTranslate.maxByOrNull { it.value }?.key ?: return null
    return PageLanguages(source, pages)
}

/** What happened when Holder tried to translate an attachment's text. */
internal sealed interface AttachmentTranslationOutcome {
    /** Nothing to do: translated already, deleted by the user, in the target already, or ML Kit is off. */
    data object NotNeeded : AttachmentTranslationOutcome
    data object Translated : AttachmentTranslationOutcome
    /** Waiting for these languages to be downloaded. */
    data class NeedsLanguages(val languages: List<String>) : AttachmentTranslationOutcome
}

/**
 * Translates the saved text of an attachment into the Primary language and saves it as an
 * automatic translation. A translation from another device, or one the user deleted, is left
 * alone. When a language isn't on the device, it is remembered in [AttachmentTranslationNeeds]
 * and the translation runs again once the language is downloaded.
 */
internal suspend fun translateAttachmentText(
    context: Context,
    project: String,
    extractionId: String,
): AttachmentTranslationOutcome {
    if (OnDeviceMlKit.allowed(context).first() != true) return AttachmentTranslationOutcome.NotNeeded
    val target = PrimaryLanguage.get(context)
    val pinned = HolderNative.pendingAutomaticTranslation(project, extractionId, target)
    if (pinned == null) {
        AttachmentTranslationNeeds.clear(context, project, extractionId)
        return AttachmentTranslationOutcome.NotNeeded
    }
    val identified = identifyPages(pinned.pages.map { it.text }) { identifyLanguage(context, it) }
        .map { it?.let(::translatableLanguage) }
    val plan = planPageLanguages(pinned.pages.map { it.text }, identified, target)
    if (plan == null) {
        AttachmentTranslationNeeds.clear(context, project, extractionId)
        return AttachmentTranslationOutcome.NotNeeded
    }
    val missing = missingLanguages(
        needed = (plan.pages.filterNotNull() + target).distinct(),
        installed = {
            TranslationModels.refresh(context)
            TranslationModels.downloaded.value.orEmpty()
        },
        record = { AttachmentTranslationNeeds.record(context, project, extractionId, it) },
    )
    if (missing.isNotEmpty()) {
        retryIfTargetChanged(target, current = { PrimaryLanguage.get(context) }) {
            AttachmentTranslationNeeds.retry(context, everything = true)
        }
        return AttachmentTranslationOutcome.NeedsLanguages(missing)
    }
    val pages = translateByLanguage(pinned.pages, plan.pages) { pages, source ->
        translatePages(context, pages, source, target)
    }
    HolderNative.saveAutomaticTranslation(
        project,
        NewTranslation(
            pinned.source, target, pages, ML_KIT_TRANSLATION.copy(sourceLanguage = plan.source),
            title = translateDocumentTitle(context, pinned.title, target),
            sourceTitle = pinned.title,
        ),
    )
    AttachmentTranslationNeeds.clear(context, project, extractionId)
    return AttachmentTranslationOutcome.Translated
}

/**
 * Each page's language when identification is confident, else null; blank pages are null. A
 * failure to identify is an error to retry, not an answer, so it is thrown.
 */
internal suspend fun identifyPages(texts: List<String>, identify: suspend (String) -> LanguageEstimate): List<String?> =
    texts.map { text ->
        currentCoroutineContext().ensureActive()
        if (text.isBlank()) null else (identify(text) as? LanguageEstimate.Confident)?.language?.languageTag
    }

/**
 * Queues a [retry] when the Primary language is no longer [target]. Called after recording a
 * wait, so a change is seen either here or by the retry the change queues itself.
 */
internal suspend fun retryIfTargetChanged(target: String, current: suspend () -> String, retry: () -> Unit) {
    if (current() != target) retry()
}

/**
 * Runs [translate], and on an error other than the text being gone, [wait]s for the retry
 * worker to try again.
 */
internal suspend fun translateOrWait(translate: suspend () -> Unit, wait: () -> Unit) {
    try {
        translate()
    } catch (cancelled: CancellationException) {
        throw cancelled
    } catch (_: NotFoundException) {
        // The project or text is gone.
    } catch (_: Exception) {
        wait()
    }
}

/**
 * The [needed] languages that aren't [installed]. Holder [record]s the wait before checking a
 * second time, so a download that finishes in between is seen either here or by the retry the
 * download queues.
 */
internal suspend fun missingLanguages(
    needed: List<String>,
    installed: suspend () -> Set<String>,
    record: (List<String>) -> Unit,
): List<String> {
    val missing = installed().let { now -> needed.filter { it !in now } }
    if (missing.isEmpty()) return missing
    record(missing)
    val still = installed().let { now -> needed.filter { it !in now } }
    if (still.isNotEmpty() && still != missing) record(still)
    return still
}

/**
 * Translates each run of pages in the same language together, and keeps pages with no
 * language (blank, or in the target already) as they are.
 */
internal suspend fun translateByLanguage(
    pages: List<ExtractionPage>,
    languages: List<String?>,
    translate: suspend (List<ExtractionPage>, String) -> List<TranslationPage>,
): List<TranslationPage> {
    val result = mutableListOf<TranslationPage>()
    var start = 0
    while (start < pages.size) {
        val language = languages[start]
        var end = start + 1
        while (end < pages.size && languages[end] == language) end++
        val run = pages.subList(start, end)
        result += if (language == null) run.map { TranslationPage(it.pageNumber, it.text) } else translate(run, language)
        start = end
    }
    return result
}

/**
 * Translates [asset]'s saved text, if it has any. A failure leaves the translation waiting for
 * the retry worker, so indexing still succeeds.
 */
internal suspend fun translateAttachment(context: Context, project: String, asset: HolderAsset) {
    val extraction = HolderNative.readAttachmentExtraction(project, asset) ?: return
    translateOrWait({ translateAttachmentText(context, project, extraction.extractionId) }) {
        AttachmentTranslationNeeds.record(context, project, extraction.extractionId, emptyList())
        AttachmentTranslationNeeds.retry(context)
    }
}

/** True when [extractionId]'s text still needs an automatic translation into the Primary language. */
internal suspend fun attachmentTranslationPending(context: Context, project: String, extractionId: String): Boolean =
    OnDeviceMlKit.allowed(context).first() == true &&
        HolderNative.pendingAutomaticTranslation(project, extractionId, PrimaryLanguage.get(context)) != null

/**
 * Attachments whose translation is waiting for a language to be downloaded. This is a cache on
 * this device: running the translation again finds the same answer.
 */
internal object AttachmentTranslationNeeds {
    private fun prefs(context: Context) =
        context.applicationContext.getSharedPreferences("attachment_translation_needs", Context.MODE_PRIVATE)

    private fun key(project: String, extractionId: String) = "$project/$extractionId"

    /** [languages] is empty when the translation failed and waits only for the retry worker. */
    fun record(context: Context, project: String, extractionId: String, languages: List<String>) {
        prefs(context).edit().putString(key(project, extractionId), languages.joinToString(",")).apply()
    }

    fun clear(context: Context, project: String, extractionId: String) {
        prefs(context).edit().remove(key(project, extractionId)).apply()
    }

    /** The languages [extractionId]'s translation is waiting for, if any. */
    fun languages(context: Context, project: String, extractionId: String): List<String> =
        parseLanguages(prefs(context).getString(key(project, extractionId), null))

    fun observe(context: Context, project: String) = callbackFlow {
        val preferences = prefs(context)
        val prefix = "$project/"
        fun publish() {
            val waits = preferences.all.filterKeys { it.startsWith(prefix) }
                .mapKeys { it.key.removePrefix(prefix) }
                .mapValues { parseLanguages(it.value as? String) }
            trySend(waits)
        }
        val listener = SharedPreferences.OnSharedPreferenceChangeListener { _, changed ->
            if (changed == null || changed.startsWith(prefix)) publish()
        }
        preferences.registerOnSharedPreferenceChangeListener(listener)
        publish()
        awaitClose { preferences.unregisterOnSharedPreferenceChangeListener(listener) }
    }

    private fun parseLanguages(value: String?): List<String> =
        value?.split(',')?.filter { it.isNotEmpty() }.orEmpty()

    /** Every waiting attachment, as project and extraction ID. */
    fun all(context: Context): List<Pair<String, String>> =
        prefs(context).all.keys.mapNotNull { key ->
            val slash = key.indexOf('/')
            if (slash <= 0) null else key.substring(0, slash) to key.substring(slash + 1)
        }

    /**
     * Run when Holder opens: a download can finish after Android has reclaimed Holder's process,
     * when no callback is left to queue the retry. Only waits that can go ahead now are retried.
     */
    suspend fun resume(context: Context) {
        if (ready(context).isNotEmpty()) retry(context)
    }

    /**
     * The waits that can go ahead with the languages on this device. Empty when ML Kit isn't
     * allowed.
     */
    suspend fun ready(context: Context): List<Pair<String, String>> {
        val waits = all(context)
        if (waits.isEmpty() || OnDeviceMlKit.allowed(context).first() != true) return emptyList()
        TranslationModels.refresh(context)
        val installed = TranslationModels.downloaded.value.orEmpty()
        return waitsToRun(waits.map { it to languages(context, it.first, it.second) }, installed, everything = false)
    }

    /**
     * Tries the waiting translations again: those that can go ahead now, such as after a language
     * download, or with [everything], every wait, as after a Primary language change, which
     * changes which languages each needs.
     */
    fun retry(context: Context, everything: Boolean = false) {
        if (all(context).isEmpty()) return
        WorkManager.getInstance(context.applicationContext).enqueueUniqueWork(
            RETRY_WORK,
            ExistingWorkPolicy.APPEND_OR_REPLACE,
            OneTimeWorkRequestBuilder<AttachmentTranslationRetryWorker>()
                .setInputData(workDataOf(EVERYTHING to everything))
                .build(),
        )
    }

    /** What the retry worker is doing, or null when it isn't queued or running. */
    fun retryWork(context: Context): Flow<RetryWork?> =
        WorkManager.getInstance(context.applicationContext).getWorkInfosForUniqueWorkFlow(RETRY_WORK).map { work ->
            when {
                work.any { it.state == WorkInfo.State.RUNNING } -> RetryWork.Running(
                    work.first { it.state == WorkInfo.State.RUNNING }.progress.getString(TRANSLATING_NOW),
                )
                work.any { it.state == WorkInfo.State.ENQUEUED || it.state == WorkInfo.State.BLOCKED } -> RetryWork.Queued
                else -> null
            }
        }

    internal const val EVERYTHING = "everything"
    private const val RETRY_WORK = "attachment-translation-retry"

    /** The retry worker's progress: the "project/extraction" it is translating. */
    internal const val TRANSLATING_NOW = "translating-attachment"
}

/**
 * The waits to run: with [everything], all of them; otherwise those that can go ahead with the
 * [installed] languages, because all of their languages are there, or they have none because
 * their translation failed and waits only for a retry.
 */
internal fun <T> waitsToRun(waits: List<Pair<T, List<String>>>, installed: Set<String>, everything: Boolean): List<T> =
    waits.filter { (_, languages) -> everything || languages.all { it in installed } }.map { it.first }

/** What the retry worker does with a waiting translation that failed. */
internal enum class AfterTranslationError {
    /** The project or text is gone. */
    Forget,
    /** Try again later, with WorkManager's backoff. */
    Retry,
    /** Stop retrying, but keep waiting for the next download or Primary language change. */
    Keep,
}

internal const val TRANSLATION_RETRY_ATTEMPTS = 5

/** [attempt] counts from 0, as WorkManager's runAttemptCount does. */
internal fun afterTranslationError(error: Exception, attempt: Int): AfterTranslationError = when {
    error is NotFoundException -> AfterTranslationError.Forget
    attempt + 1 < TRANSLATION_RETRY_ATTEMPTS -> AfterTranslationError.Retry
    else -> AfterTranslationError.Keep
}

/**
 * Runs the waiting translations that [waits] selects. True when the worker should try again
 * later. A failure to select them, such as a model lookup, follows the same rules as a failed
 * translation, so no wait is lost to a temporary error.
 */
internal suspend fun runWaitingTranslations(
    attempt: Int,
    waits: suspend () -> List<Pair<String, String>>,
    translate: suspend (project: String, extraction: String) -> Unit,
    forget: (project: String, extraction: String) -> Unit,
): Boolean {
    val selected = try {
        waits()
    } catch (cancelled: CancellationException) {
        throw cancelled
    } catch (error: Exception) {
        return afterTranslationError(error, attempt) == AfterTranslationError.Retry
    }
    var retry = false
    for ((project, extraction) in selected) {
        try {
            translate(project, extraction)
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            when (afterTranslationError(error, attempt)) {
                AfterTranslationError.Forget -> forget(project, extraction)
                AfterTranslationError.Retry -> retry = true
                AfterTranslationError.Keep -> Unit
            }
        }
    }
    return retry
}

/** Translates the attachments that were waiting for a language. */
class AttachmentTranslationRetryWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result = HolderNative.asWorker {
        withContext(Dispatchers.IO) {
            val context = applicationContext
            HolderNative.initialize(
                context, java.io.File(context.filesDir, "holder"),
                context.assets.open("schema.sql").bufferedReader().use { it.readText() },
            )
            val everything = inputData.getBoolean(AttachmentTranslationNeeds.EVERYTHING, false)
            val retry = runWaitingTranslations(
                attempt = runAttemptCount,
                waits = {
                    // Without everything, the rest still miss a language: identifying theirs again
                    // would change nothing.
                    if (everything) AttachmentTranslationNeeds.all(context) else AttachmentTranslationNeeds.ready(context)
                },
                translate = { project, extraction ->
                    setProgress(workDataOf(AttachmentTranslationNeeds.TRANSLATING_NOW to "$project/$extraction"))
                    translateAttachmentText(context, project, extraction)
                },
                forget = { project, extraction -> AttachmentTranslationNeeds.clear(context, project, extraction) },
            )
            if (retry) Result.retry() else Result.success()
        }
    }
}
