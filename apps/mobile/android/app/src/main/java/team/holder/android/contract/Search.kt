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

/** The location of a match in a saved PDF extraction. */
data class SearchPdfPage(
    /** The attached PDF's asset ID. */
    val assetId: String,
    /** The original filename of the PDF. */
    val filename: String,
    /** The one-based page position in the PDF. */
    val pageNumber: Int,
)

/** A match on a single page of a saved PDF extraction. */
data class SearchPdfMatch(
    /** The resource carrying the PDF attachment. */
    val resourceId: String,
    /** The resource's current label. */
    val label: String,
    /** A highlighted excerpt from the page. */
    val snippet: String,
    /** The FTS relevance score. Lower scores rank first. */
    val rank: Double,
    /** The attachment and page of the match. */
    val pdfPage: SearchPdfPage,
    /** The saved extraction that produced this match. */
    val extractionId: String,
    /** The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex. */
    val pageTextSha256: String,
)

/** A page matching either the saved extraction or a saved translation. */
data class SearchPdfDocumentMatch(
    /** The resource carrying the PDF attachment. */
    val resourceId: String,
    /** The resource's current label. */
    val label: String,
    /** A highlighted excerpt from the page. */
    val snippet: String,
    /** The FTS relevance score. Lower scores rank first. */
    val rank: Double,
    /** The attachment and page of the match. */
    val pdfPage: SearchPdfPage,
    /** The saved extraction that produced this match. */
    val extractionId: String,
    /** The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex. */
    val pageTextSha256: String,
    /** The saved translation that matched, if the query matched translated text. */
    val translationId: String? = null,
    /** The plaintext hash of the PDF associated with a translated match. */
    val attachmentSha256: String? = null,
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

    /** Search saved PDF pages in a project, ordered by relevance, best first. */
    external fun searchPdfPages(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchPdfMatch>

    /** Search extracted and translated PDF pages in a project, ordered by relevance, best first. */
    external fun searchPdfDocumentPages(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        offset: Int = 0,
    ): List<SearchPdfDocumentMatch>
}
