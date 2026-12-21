// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** What the token is, so callers can keep only the kinds they need. */
enum class TokenKind(val value: String) {
    WORD("word"),
    NUMBER("number"),
    PUNCTUATION("punctuation"),
    SYMBOL("symbol"),
    EMOJI("emoji"),
}

/** The scheme that produced the tokens. */
enum class TokenizationScheme(val value: String) {
    INDEX("index"),
    SEGMENTS("segments"),
    STEMS("stems"),
}

/** The scheme to split and normalise with. */
enum class TokenizeRequestScheme(val value: String) {
    INDEX("index"),
    SEGMENTS("segments"),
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
    /** What the token is, so callers can keep only the kinds they need. */
    val kind: TokenKind,
    /** The token as the scheme compares it. index keeps at most the whole characters within the first 32,768 bytes, the most of a term search stores. segments case-folds words and numbers; stems case-folds them, then stems words when the language has a stemmer. Other kinds keep their text as written. */
    val normalized: String,
    /** Whether the token is a word on the language's stopword list, such as "the" or "und", so callers can set aside words that carry little meaning. Only segments and stems mark them, and only when the language has a list (Snowball's, in contract/data/stopwords); false otherwise. */
    val stopword: Boolean,
)

/** A run of the input text, by UTF-8 byte offsets. */
data class Span(
    /** Offset of the run's first byte. */
    val start: Int,
    /** Offset just past the run's last byte. */
    val end: Int,
)

/** The tokens of one input text, in order. */
data class Tokenization(
    /** The scheme that produced the tokens. */
    val scheme: TokenizationScheme,
    /** The language the request gave, or null when it gave none and for index, which uses none. */
    val language: String? = null,
    /** The code that chose Snowball's stemmer, the language's primary subtag such as en, or null when no words were stemmed: for segments and index, and for stems without a language Snowball knows. */
    val stemmer: String? = null,
    /** The ISO 639-1 code of the stopword list that marked tokens, such as no for nb, or null when no list applied: for index, and without a language that has one. */
    val stopwords: String? = null,
    /** What divided the text, as segment reports it, or null for index, which divides it as search does. */
    val segmenter: String? = null,
    /** Holder's version of its schemes, raised whenever their splitting, folding, stemming or stopwords change, so stored results can tell they are stale. */
    val version: Int,
    /** The Unicode version core's character data follows, such as 16.0.0. */
    val unicodeVersion: String,
    /** Every token, in input order: for segments and stems, everything but spaces. */
    val tokens: List<Token>,
    /** Each sentence, as segment finds them, or null for index. */
    val sentences: List<Span>? = null,
)

/** The tokens and sentences of one input text, in order. */
data class Segmentation(
    /** What divided the text: the host's segmenter, such as ICU's, or core's own fallback. */
    val segmenter: String,
    /** Every run of the text that isn't whitespace: each word, number, punctuation mark, symbol and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a token becomes a token of its own, as does a punctuation mark beside it. Only whitespace lies between them. */
    val tokens: List<Span>,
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

/** Text to divide into tokens and sentences. */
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
     * matches. It does not depend on language and reports none. segments takes every token segment
     * finds for the language, with its kind, and case-folds words and numbers. stems also reduces
     * words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
     * stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
     * they used. Results carry a version, so stored ones can tell when they are stale.
     */
    external fun tokenize(
        request: TokenizeRequest,
    ): Tokenization

    /**
     * Divide text into tokens and sentences.
     * The caller chooses the language; null asks for division without one. A registered
     * TextSegmenter does the work, so languages written without spaces are divided properly;
     * without one, core divides by Unicode's character properties, and segmenter says which did
     * it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
     * one's kind.
     */
    external fun segment(
        request: SegmentRequest,
    ): Segmentation
}
