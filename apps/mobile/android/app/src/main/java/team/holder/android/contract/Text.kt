// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** The scheme that produced the tokens. */
enum class TokenizationScheme(val value: String) {
    INDEX("index"),
    WORDS("words"),
    STEMS("stems"),
}

/** The scheme to split and normalise with. */
enum class TokenizeRequestScheme(val value: String) {
    INDEX("index"),
    WORDS("words"),
    STEMS("stems"),
}

/** One token of the input text. */
data class Token(
    /** Offset of the token's first byte in the UTF-8 input. */
    val start: Int,
    /** Offset just past the token's last byte. */
    val end: Int,
    /** The token as it appears in the input. */
    val text: String,
    /** The token as the scheme compares it. index keeps at most the whole characters within the first 32,768 bytes, the most of a term search stores. words gives the word case-folded; stems gives it case-folded, then stemmed when the language has a stemmer. */
    val normalized: String,
)

/** The tokens of one input text, in order. */
data class Tokenization(
    /** The scheme that produced the tokens. */
    val scheme: TokenizationScheme,
    /** The language the scheme used, or null when it processed the text without one: words reports the language it gave the segmenter, and stems reports null when no language was given or none of its stemmers knows it. */
    val language: String? = null,
    /** Every token, in input order. */
    val tokens: List<Token>,
)

/** A run of the input text, by UTF-8 byte offsets. */
data class Span(
    /** Offset of the run's first byte. */
    val start: Int,
    /** Offset just past the run's last byte. */
    val end: Int,
)

/** The words and sentences of one input text, in order. */
data class Segmentation(
    /** What divided the text: the host's segmenter, such as ICU's, or core's own fallback. */
    val segmenter: String,
    /** Each word, number or ideograph run; spaces and punctuation between them are left out. */
    val words: List<Span>,
    /** Each sentence, without the spaces around it. */
    val sentences: List<Span>,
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

/** Text to divide into words and sentences. */
data class SegmentRequest(
    /** The text to divide. */
    val text: String,
    /** The text's language, or null to divide it without one. Required: the caller chooses. */
    val language: String? = null,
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
     * matches. It does not depend on language and reports none. words takes the words segment
     * finds for the language and case-folds them. stems also reduces them with Snowball's
     * stemmer for the language's primary subtag, keeping accents, which the stemmers need.
     */
    external fun tokenize(
        request: TokenizeRequest,
    ): Tokenization

    /**
     * Divide text into words and sentences.
     * The caller chooses the language; null asks for division without one. A registered
     * TextSegmenter does the work, so languages written without spaces are divided properly;
     * without one, core divides at spaces and punctuation, and segmenter says which did it.
     */
    external fun segment(
        request: SegmentRequest,
    ): Segmentation
}
