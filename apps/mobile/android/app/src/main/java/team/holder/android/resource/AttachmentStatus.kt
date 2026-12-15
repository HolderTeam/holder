package team.holder.android.resource

import team.holder.android.contract.AttachmentSummary
import team.holder.android.contract.AttachmentTranslation

/** The translation of [summary]'s current text into [language], if there is one. */
internal fun currentTranslation(summary: AttachmentSummary?, language: String): AttachmentTranslation? =
    summary?.translations?.firstOrNull { it.sourceIsCurrent == true && it.targetLanguage == language }

/** The lines of a PDF's Resources row. */
internal data class AttachmentRowText(
    /** The title, translated where possible, with the original in brackets. */
    val headline: String,
    /** The file name and page count. */
    val details: String?,
    /** What Holder has made: "Text (French) · English". */
    val layers: String?,
)

/**
 * The row's text. Only translations of the current text are listed, as the viewer opens only
 * those. No Google attribution here: the title is a single line that may soon come from
 * elsewhere, and the viewer shows the badge beside the translated text.
 */
internal fun attachmentRowText(
    summary: AttachmentSummary?,
    fileName: String,
    primaryLanguage: String,
    languageName: (String) -> String,
): AttachmentRowText {
    val current = summary?.translations.orEmpty().filter { it.sourceIsCurrent == true }
    val original = summary?.title
    val translated = currentTranslation(summary, primaryLanguage)?.title
    val headline = when {
        translated != null && original != null && translated != original -> "$translated ($original)"
        else -> translated ?: original ?: fileName
    }
    val details = listOfNotNull(
        fileName.takeUnless { it == headline },
        summary?.pageCount?.let { if (it == 1) "1 page" else "$it pages" },
    ).joinToString(" · ").ifEmpty { null }
    val source = current.firstNotNullOfOrNull { it.sourceLanguage }
    val text = summary?.extractionId?.let { if (source == null) "Text" else "Text (${languageName(source)})" }
    val targets = current.map { it.targetLanguage }.distinct().sortedBy { it != primaryLanguage }
    val layers = (listOfNotNull(text) + targets.map(languageName)).joinToString(" · ").ifEmpty { null }
    return AttachmentRowText(headline, details, layers)
}

/** What the attachment translation retry worker is doing. It serves every project. */
internal sealed interface RetryWork {
    data object Queued : RetryWork
    /** [translating] is the "project/extraction" in hand, if any. */
    data class Running(val translating: String?) : RetryWork
}

/** What a PDF's row says about work still to do. */
internal sealed interface AttachmentProgress {
    data object Reading : AttachmentProgress
    data object Translating : AttachmentProgress
    data object Queued : AttachmentProgress
    /** The translation is waiting, but nothing is going to run it. */
    data object Stopped : AttachmentProgress
    data class NeedsLanguages(val languages: List<String>) : AttachmentProgress
}

/**
 * The row's progress. [waiting] is the attachment's saved wait, if any, and [self] its
 * "project/extraction". [changing] are the languages being downloaded: one that has just
 * finished keeps the wait queued until the retry worker it starts shows up.
 */
internal fun attachmentProgress(
    stage: AttachmentIndexStage?,
    waiting: List<String>?,
    installed: Set<String>,
    changing: Set<String>,
    retry: RetryWork?,
    self: String,
): AttachmentProgress? {
    val missing = waiting.orEmpty().filterNot { it in installed }
    return when {
        missing.isNotEmpty() -> AttachmentProgress.NeedsLanguages(missing)
        stage == AttachmentIndexStage.Reading -> AttachmentProgress.Reading
        stage == AttachmentIndexStage.Translating -> AttachmentProgress.Translating
        waiting == null -> null
        retry is RetryWork.Running && retry.translating == self -> AttachmentProgress.Translating
        retry != null -> AttachmentProgress.Queued
        waiting.any { it in changing } -> AttachmentProgress.Queued
        else -> AttachmentProgress.Stopped
    }
}

/**
 * The language to offer once while Resources is open, as "extraction/language" and the language.
 * Waits already there when the screen opened ([seen]) or [asked] about are left to the row, as
 * are languages already installed or downloading, and other cards' attachments.
 */
internal fun languageToOffer(
    waits: Map<String, List<String>>,
    seen: Set<String>,
    asked: Set<String>,
    extractions: Set<String>,
    installed: Set<String>,
    changing: Set<String>,
): Pair<String, String>? {
    for ((extraction, languages) in waits) {
        if (extraction !in extractions) continue
        for (language in languages) {
            val key = "$extraction/$language"
            if (key in seen || key in asked || language in installed || language in changing) continue
            return key to language
        }
    }
    return null
}

/**
 * Whether the offered "extraction/language" [key] is still worth asking about: the extraction is
 * still among [extractions], the wait still needs the language, and it isn't installed or
 * downloading.
 */
internal fun offerStillNeeded(
    key: String,
    waits: Map<String, List<String>>,
    extractions: Set<String>,
    installed: Set<String>,
    changing: Set<String>,
): Boolean {
    val extraction = key.substringBeforeLast('/')
    val language = key.substringAfterLast('/')
    return extraction in extractions && language in waits[extraction].orEmpty() &&
        language !in installed && language !in changing
}

/**
 * The texts that still lack a current translation into [primaryLanguage]: the ones whose rows
 * show a wait. One synced from another device settles the rest.
 */
internal fun untranslatedExtractions(summaries: Collection<AttachmentSummary>, primaryLanguage: String): Set<String> =
    summaries.filter { currentTranslation(it, primaryLanguage) == null }.mapNotNull { it.extractionId }.toSet()

/** Every "extraction/language" in [waits]. */
internal fun waitKeys(waits: Map<String, List<String>>): Set<String> =
    waits.flatMap { (extraction, languages) -> languages.map { "$extraction/$it" } }.toSet()
