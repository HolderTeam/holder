// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Stable fact identity. */
enum class LanguageSampleKind(val value: String) {
    DOCUMENT_LANGUAGE_SAMPLE("document.language_sample"),
}

/** Stable fact identity. */
enum class SourceLanguageKind(val value: String) {
    DOCUMENT_SOURCE_LANGUAGE("document.source_language"),
}

/** Reference to text evidence available for a language detection attempt. */
data class LanguageSample(
    /** Stable fact identity. */
    val kind: LanguageSampleKind = LanguageSampleKind.DOCUMENT_LANGUAGE_SAMPLE,
    /** The run-local evidence reference. */
    val value: String,
) : Fact

/** The accepted source language of the input. */
data class SourceLanguage(
    /** Stable fact identity. */
    val kind: SourceLanguageKind = SourceLanguageKind.DOCUMENT_SOURCE_LANGUAGE,
    /** Canonical language tag, such as fr. */
    val value: String,
) : Fact
