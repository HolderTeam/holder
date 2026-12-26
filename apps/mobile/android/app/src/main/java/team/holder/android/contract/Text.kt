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

/** How the text is written. For markdown, headings, emphasis and link text weigh more; code, HTML, link targets and markup are left out. */
enum class KeyphraseRequestFormat(val value: String) {
    PLAIN("plain"),
    MARKDOWN("markdown"),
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
    /** The code that chose the stemmer stems used, the language's primary subtag such as en, or null when it had none: for segments and index, and for stems without a language Snowball knows. */
    val stemmer: String? = null,
    /** The ISO 639-1 code of the stopword list the scheme used, such as no for nb, or null when it had none: for index, and without a language that has a list. */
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
    /** Every run of the text that isn't whitespace: each word, number, punctuation mark, symbol and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a token becomes a token of its own, as does a punctuation mark beside it. Only whitespace lies between them. Emoji and symbols beside a word are tokens of their own, as in "shoes" and "❤️", or "#" and "hashtag": a card's tags come from its tag operations, not from here. So are numbers words don't hold, such as ², ½ and ①. */
    val tokens: List<Span>,
    /** Each sentence, without the spaces around it. */
    val sentences: List<Span>,
)

/** Two edits of one text, merged. */
data class MergedText(
    /** The text with both edits; null when they clash, changing the same lines or lines next to each other. */
    val text: String? = null,
)

/** One phrase that says what the text is about. */
data class Keyphrase(
    /** The phrase as written most often, its words joined by single spaces: what to show people, never a stem. */
    val text: String,
    /** The phrase's words as tokenize's stems scheme normalises them, joined by single spaces: the same for "Search indexes" and "search index", and comparable with term statistics. */
    val key: String,
    /** How well the phrase describes the text, above 0 and below 1, higher being better. Comparable within one result, not across texts. */
    val score: Double,
    /** Where the phrase occurs, in text order, from its first word's start to its last word's end. */
    val occurrences: List<Span>,
)

/** The best phrases of one input text, best first. */
data class Keyphrases(
    /** The language the request gave. */
    val language: String? = null,
    /** The code that chose the stemmer keys use, as tokenize's stems scheme reports it. */
    val stemmer: String? = null,
    /** The stopword list phrases may not begin or end with, as tokenize's stems scheme reports it. */
    val stopwords: String? = null,
    /** What divided the text, as segment reports it. */
    val segmenter: String,
    /** Holder's version of keyphrase extraction, raised whenever its candidates, scoring or merging change. */
    val version: Int,
    /** The version of the stems scheme keys come from, as tokenize reports it. */
    val textVersion: Int,
    /** The Unicode version core's character data follows, such as 16.0.0. */
    val unicodeVersion: String,
    /** The phrases, best first; equal scores in text order. */
    val keyphrases: List<Keyphrase>,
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

/** Two edits of one text, and the text both started from. */
data class MergeTextRequest(
    /** The text both edits started from. */
    val base: String,
    /** One edit. */
    val mine: String,
    /** The other edit. */
    val theirs: String,
)

/** Text to find keyphrases in, and how many. */
data class KeyphraseRequest(
    /** The text to read. */
    val text: String,
    /** The text's language, or null to read it without one. Required: the caller chooses. */
    val language: String? = null,
    /** How the text is written. For markdown, headings, emphasis and link text weigh more; code, HTML, link targets and markup are left out. */
    val format: KeyphraseRequestFormat,
    /** The most phrases to return. */
    val limit: Int = 10,
    /** The most words in a phrase. */
    val maxWords: Int = 3,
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

    /**
     * Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.
     * For an editor whose text changed while a save was under way: base is the text it sent, mine the text it
     * holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.
     */
    external fun mergeText(
        request: MergeTextRequest,
    ): MergedText

    /**
     * Find the phrases that best say what a text is about.
     * Reads the text alone: nothing about other texts or a project. Candidates are runs of up
     * to max_words words and numbers within a sentence, beginning and ending with a word that
     * is not a stopword, so "bank of England" can be one. Each word is scored from the text
     * itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
     * how early, how often capitalised, how many sentences hold it and how varied its
     * neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
     * same key are one; a phrase that only occurs within a longer one, which occurs at least
     * twice, gives way to it; one that shares at least 80% of its character trigrams with a
     * better phrase, or occurs once and contains one, is left out.
     */
    external fun extractKeyphrases(
        request: KeyphraseRequest,
    ): Keyphrases
}
