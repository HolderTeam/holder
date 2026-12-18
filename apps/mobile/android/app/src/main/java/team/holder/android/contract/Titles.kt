// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Stable fact identity. */
enum class UsableTitleKind(val value: String) {
    TITLE_USABLE("title.usable"),
}

/** An accepted title for the input in focus. */
data class UsableTitle(
    /** Stable fact identity. */
    val kind: UsableTitleKind = UsableTitleKind.TITLE_USABLE,
    /** The title accepted by the action that produced it. */
    val value: String,
) : Fact
