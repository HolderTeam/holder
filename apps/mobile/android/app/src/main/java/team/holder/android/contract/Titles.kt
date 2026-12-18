// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Stable fact identity. */
enum class UsableTitleKind(val value: String) {
    TITLE_USABLE("title.usable"),
}

/** Stable fact identity. */
enum class TitleSourceTextAvailableKind(val value: String) {
    TITLE_SOURCE_TEXT_AVAILABLE("title.source_text_available"),
}

/** Stable fact identity. */
enum class TitleModelReadyKind(val value: String) {
    TITLE_MODEL_READY("title.model_ready"),
}

/** An accepted title for the input in focus. */
data class UsableTitle(
    /** Stable fact identity. */
    val kind: UsableTitleKind = UsableTitleKind.TITLE_USABLE,
    /** The title accepted by the action that produced it. */
    val value: String,
) : Fact

/** Whether this title request has source text that can be passed to a model. */
data class TitleSourceTextAvailable(
    /** Stable fact identity. */
    val kind: TitleSourceTextAvailableKind = TitleSourceTextAvailableKind.TITLE_SOURCE_TEXT_AVAILABLE,
    /** True when the source has nonblank text. */
    val value: Boolean,
) : Fact

/** A model selected and available for this title request. */
data class TitleModelReady(
    /** Stable fact identity. */
    val kind: TitleModelReadyKind = TitleModelReadyKind.TITLE_MODEL_READY,
    /** The selected runner and model reference. */
    val value: String,
) : Fact
