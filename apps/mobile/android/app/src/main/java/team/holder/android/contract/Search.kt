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
}
