package team.holder.android.language

import android.content.Context
import com.google.mlkit.nl.languageid.LanguageIdentification
import com.google.mlkit.nl.languageid.LanguageIdentificationOptions
import java.util.Locale
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.tasks.await
import kotlinx.coroutines.withContext
import team.holder.android.OnDeviceMlKit

/** A possible language for some text, as a BCP 47 tag with ML Kit's confidence from 0 to 1. */
internal data class LanguageCandidate(val languageTag: String, val confidence: Float)

/** What on-device identification concluded. It never changes the text it was given. */
internal sealed interface LanguageEstimate {
    /** One language clearly leads. [alternatives] are weaker candidates, strongest first. */
    data class Confident(val language: LanguageCandidate, val alternatives: List<LanguageCandidate>) : LanguageEstimate

    /** No language clearly leads. [candidates] may be empty when nothing was recognised. */
    data class Uncertain(val candidates: List<LanguageCandidate>) : LanguageEstimate

    /** The text was empty or only whitespace, so identification was not attempted. */
    data object NoText : LanguageEstimate
}

// ML Kit's own threshold for a single answer. Confidences sum to at most 1, so a candidate at or
// above it always leads.
private const val CONFIDENT = 0.5f
private const val CANDIDATE = 0.1f
private const val MAX_CANDIDATES = 3

// Enough text to identify a language. Long cards are sampled, never changed.
private const val SAMPLE_CHARS = 4096

private val LEGACY_TAGS = mapOf("iw" to "he", "ji" to "yi", "in" to "id", "jw" to "jv")

/**
 * Identifies the language of [text] on the device. Short input such as a title or phrase is
 * attempted; weak evidence comes back as [LanguageEstimate.Uncertain] rather than as a guess.
 * Fails when the privacy setting does not allow ML Kit.
 */
internal suspend fun identifyLanguage(context: Context, text: String): LanguageEstimate {
    val sample = identificationSample(text) ?: return LanguageEstimate.NoText
    OnDeviceMlKit.checkAllowed(context, "Strict Privacy Mode disables language identification.")
    return withContext(Dispatchers.Default) {
        OnDeviceMlKit.initialize(context)
        val identifier = LanguageIdentification.getClient(
            LanguageIdentificationOptions.Builder().setConfidenceThreshold(CANDIDATE).build(),
        )
        try {
            val found = identifier.identifyPossibleLanguages(sample).await()
            interpretLanguages(found.map { LanguageCandidate(it.languageTag, it.confidence) })
        } finally {
            identifier.close()
        }
    }
}

/** The text to classify, or null when there is nothing to identify. */
internal fun identificationSample(text: String): String? {
    val trimmed = text.trim()
    if (trimmed.isEmpty()) return null
    if (trimmed.length <= SAMPLE_CHARS) return trimmed
    val end = if (Character.isHighSurrogate(trimmed[SAMPLE_CHARS - 1])) SAMPLE_CHARS - 1 else SAMPLE_CHARS
    return trimmed.substring(0, end)
}

/** Turns ML Kit's candidates into an estimate, dropping "und" and normalising tags. */
internal fun interpretLanguages(found: List<LanguageCandidate>): LanguageEstimate {
    val ranked = found
        .mapNotNull { candidate ->
            normalizeLanguageTag(candidate.languageTag)?.let { candidate.copy(languageTag = it) }
        }
        .groupBy { it.languageTag }
        .map { (_, same) -> same.maxBy { it.confidence } }
        .filter { it.confidence >= CANDIDATE }
        .sortedByDescending { it.confidence }
    val top = ranked.firstOrNull()
    return if (top != null && top.confidence >= CONFIDENT) {
        LanguageEstimate.Confident(top, ranked.drop(1).take(MAX_CANDIDATES))
    } else {
        LanguageEstimate.Uncertain(ranked.take(MAX_CANDIDATES))
    }
}

/** A well-formed BCP 47 tag, or null for ML Kit's undetermined result. */
internal fun normalizeLanguageTag(tag: String): String? {
    val parts = tag.trim().replace('_', '-').split('-').filter { it.isNotEmpty() }
    val language = parts.firstOrNull()?.lowercase(Locale.ROOT) ?: return null
    if (language == "und") return null
    val rest = parts.drop(1).map { part ->
        when (part.length) {
            4 -> part.lowercase(Locale.ROOT).replaceFirstChar { it.titlecase(Locale.ROOT) }
            2 -> part.uppercase(Locale.ROOT)
            else -> part.lowercase(Locale.ROOT)
        }
    }
    return (listOf(LEGACY_TAGS[language] ?: language) + rest).joinToString("-")
}

/** The language's name in [displayLocale], such as "French" or "Japanese (Latin)". */
internal fun languageDisplayName(languageTag: String, displayLocale: Locale = Locale.getDefault()): String {
    val name = Locale.forLanguageTag(languageTag).getDisplayName(displayLocale)
    return if (name.isBlank()) languageTag else name.replaceFirstChar { it.titlecase(displayLocale) }
}
