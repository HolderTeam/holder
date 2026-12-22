// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** A card matching a full-text query. */
data class SearchCard(
    /** The matching card's ID. */
    val cardId: String,
    /** The card's current title. */
    val title: String,
    /** When the card was last updated. */
    val updatedAt: Long,
    /** When the card was created. */
    val createdAt: Long,
    /** A highlighted excerpt from the match. */
    val snippet: String,
    /** The FTS relevance score; lower scores rank first. */
    val rank: Double,
)

/** An AI message matching a full-text query. */
data class SearchMessage(
    /** The matching message's ID. */
    val messageId: String,
    /** When the message was created. */
    val createdAt: Long,
    /** A highlighted excerpt from the match. */
    val snippet: String,
    /** The FTS relevance score; lower scores rank first. */
    val rank: Double,
)

/** A resource matching a full-text query. */
data class SearchResource(
    /** The matching resource's ID. */
    val resourceId: String,
    /** The resource's current label. */
    val label: String,
    /** A highlighted excerpt from the match. */
    val snippet: String,
    /** The FTS relevance score. Lower scores rank first. */
    val rank: Double,
)

/** The location of a match in an attached PDF. */
data class SearchPdfPage(
    /** The attached PDF's asset ID. */
    val assetId: String,
    /** The original filename of the PDF. */
    val filename: String,
    /** The one-based page position in the PDF. */
    val pageNumber: Int,
)

/** A matched range in plain UTF-8 text. */
data class SearchTextRange(
    /** The inclusive byte offset of the match. */
    val startByte: Int,
    /** The exclusive byte offset of the match. */
    val endByte: Int,
)

/** A page matching either saved extracted text or a saved translation. */
data class SearchPdfMatch(
    /** The resource carrying the PDF attachment. */
    val resourceId: String,
    /** The resource's current label. */
    val label: String,
    /** A plain-text excerpt from the page. */
    val snippet: String,
    /** The FTS relevance score. Lower scores rank first. */
    val rank: Double,
    /** The attachment and page of the match. */
    val pdfPage: SearchPdfPage,
    /** The saved extraction that matched or served as the source for the translation. */
    val extractionId: String,
    /** The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex. */
    val pageTextSha256: String,
    /** The saved translation that matched, if the query matched translated text. */
    val translationId: String? = null,
    /** The plaintext hash of the PDF attachment at the time of the match. */
    val attachmentSha256: String? = null,
    /** The matched ranges in the excerpt, in order without overlaps. */
    val snippetRanges: List<SearchTextRange>,
    /** The matched ranges in the full page identified by page_text_sha256, in order without overlaps. */
    val pageMatchRanges: List<SearchTextRange>,
)

/** How often one term occurs across the counted cards. */
data class TermStatistic(
    /** The term asked for. */
    val term: String,
    /** How many counted cards contain it, 0 when none do. */
    val cards: Long,
    /** How many times it occurs in them altogether. */
    val occurrences: Long,
)

/** Word and number counts across a project's live cards, by their stems scheme forms. */
data class TermStatistics(
    /** The primary subtag the cards were tokenised with, or null for none. */
    val language: String? = null,
    /** What divided the text, as tokenize reports it. */
    val segmenter: String,
    /** The stemmer used, as tokenize reports it, or null when there was none. */
    val stemmer: String? = null,
    /** Holder's version of its schemes, as tokenize reports it. */
    val version: Int,
    /** The Unicode version core's character data follows. */
    val unicodeVersion: String,
    /** How many live cards the project has. */
    val liveCards: Long,
    /** How many of them the totals describe. Every total covers exactly these cards. */
    val countedCards: Long,
    /** How many different terms the counted cards hold. */
    val distinctTerms: Long,
    /** How many terms the counted cards hold altogether. */
    val occurrences: Long,
    /** Whether every live card was counted as it stands. False when counting ran out of time or a card changed meanwhile: ask again to count the rest, and until then a zero may only mean not counted yet. While cards that have left, such as trashed ones, are still being removed, every count is zero: the counted cards are always live ones. */
    val complete: Boolean,
    /** Each term asked for, in the same order. */
    val terms: List<TermStatistic>,
)

/** Terms to count across one project's cards, in one language. */
data class TermStatisticsRequest(
    /** The project whose cards to count. */
    val projectId: String,
    /** The language to tokenise the cards with, or null to tokenise them without one. Counts are kept by the primary subtag, so en and en-GB share them. Required: the caller chooses. */
    val language: String? = null,
    /** At most 1,000 terms, together at most 64 KiB, as tokenize's stems scheme normalises them: lookups are exact. */
    val terms: List<String>,
)

/** The search operations of core's C API. Each fails with a [ContractException]. */
object Search {
    init {
        System.loadLibrary("holder_jni")
    }

    /** Search a project's cards, ordered by relevance, best first. */
    external fun searchCards(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchCard>

    /** Find live cards by their attached image and PDF text, once per card, best match first. */
    external fun searchAttachmentCards(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchCard>

    /** Find live cards with exactly this title, ordered by card ID. */
    external fun searchCardsByExactTitle(
        contextHandle: Long,
        projectId: String,
        title: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<CardSummary>

    /** Search a project's AI messages, ordered by relevance, best first. */
    external fun searchAiMessages(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchMessage>

    /** Search a project's resources, ordered by relevance, best first. */
    external fun searchResources(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchResource>

    /** Search extracted and translated PDF pages in a project, ordered by relevance, best first. */
    external fun searchPdfPages(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchPdfMatch>

    /**
     * Count how often terms occur across a project's live cards.
     * Counts words and numbers in each card's title and body, as search indexes them, by the
     * forms tokenize's stems scheme gives them in the language; stopwords are counted too.
     * Counts are kept on this device, never in project files, and brought up to date as they
     * are read, so a read may take a while after many changes. It stops counting after a
     * couple of seconds and says so; the work done is kept.
     */
    external fun getTermStatistics(
        contextHandle: Long,
        request: TermStatisticsRequest,
    ): TermStatistics
}
