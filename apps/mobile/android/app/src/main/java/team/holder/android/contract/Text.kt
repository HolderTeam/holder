// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** The scheme that produced the tokens. */
enum class TokenizationScheme(val value: String) {
    INDEX("index"),
}

/** The scheme to split and normalise with. */
enum class TokenizeRequestScheme(val value: String) {
    INDEX("index"),
}

/** One token of the input text. */
data class Token(
    /** Offset of the token's first byte in the UTF-8 input. */
    val start: Int,
    /** Offset just past the token's last byte. */
    val end: Int,
    /** The token as it appears in the input. */
    val text: String,
    /** The token as the scheme compares it. index keeps at most the whole characters within the first 32,768 bytes, the most of a term search stores. */
    val normalized: String,
)

/** The tokens of one input text, in order. */
data class Tokenization(
    /** The scheme that produced the tokens. */
    val scheme: TokenizationScheme,
    /** The language the scheme used, or null when it processed the text without one. */
    val language: String? = null,
    /** Every token, in input order. */
    val tokens: List<Token>,
)

/** Text to split into tokens, and how. */
data class TokenizeRequest(
    /** The text to split. */
    val text: String,
    /** The text's language, or null to process it without one. Required: the caller chooses. */
    val language: String? = null,
    /** The scheme to split and normalise with. */
    val scheme: TokenizeRequestScheme,
)

/** The text operations of core's C API. Each fails with a [ContractException]. */
object Text {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Split text into tokens with a named scheme.
     * The caller chooses the language. Null asks for processing without one; core never
     * substitutes a device setting such as the primary language. index splits and normalises
     * text as Holder's search index does, so its normalised tokens are the terms search
     * matches. It does not depend on language and reports none.
     */
    external fun tokenize(
        request: TokenizeRequest,
    ): Tokenization
}
