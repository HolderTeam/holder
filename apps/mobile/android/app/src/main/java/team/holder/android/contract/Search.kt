// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** How it was found: vocabulary, by matching the card's words against the project's tags; similar, only because similar cards carry it. */
enum class SuggestedTagFoundBy(val value: String) {
    VOCABULARY("vocabulary"),
    SIMILAR("similar"),
}

/** How it was found: vocabulary, by matching the card's words against the project's titles. */
enum class SuggestedLinkFoundBy(val value: String) {
    VOCABULARY("vocabulary"),
}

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
    /** What kind of card this is, as on the card: null for a plain card. */
    val cardType: String? = null,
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

/** One phrase that says what a card is about. */
data class CardKeyphrase(
    /** The phrase as written most often, its words joined by single spaces: what to show people, never a stem. */
    val text: String,
    /** The phrase's words as tokenize's stems scheme normalises them, joined by single spaces. */
    val key: String,
    /** How well the phrase describes the card, above 0 and below 1, higher being better. Comparable within one result, not across cards. */
    val score: Double,
    /** Where the phrase occurs in the card's title, in order. */
    val title: List<Span>,
    /** Where the phrase occurs in the card's body, in order. */
    val body: List<Span>,
)

/** The best phrases of one card, best first. */
data class CardKeyphrases(
    /** The primary subtag the card and the project's cards were tokenised with, or null for none. */
    val language: String? = null,
    /** The code that chose the stemmer keys use, as tokenize's stems scheme reports it. */
    val stemmer: String? = null,
    /** The stopword list phrases may not begin or end with, as tokenize's stems scheme reports it. */
    val stopwords: String? = null,
    /** What divided the text, as segment reports it. */
    val segmenter: String,
    /** Holder's version of keyphrase extraction, as extract_keyphrases reports it. */
    val version: Int,
    /** The version of the stems scheme keys come from, as tokenize reports it. */
    val textVersion: Int,
    /** The Unicode version core's character data follows. */
    val unicodeVersion: String,
    /** How many live cards the project has, as term statistics report it. */
    val liveCards: Long,
    /** How many of them rarity was measured across, as term statistics report it. */
    val countedCards: Long,
    /** Whether every live card was counted, as term statistics report it. When false, ask again for rarity across more of the project. */
    val complete: Boolean,
    /** The phrases, best first; equal scores in text order. */
    val keyphrases: List<CardKeyphrase>,
)

/** Another live card in the project that shares telling words with the card. */
data class SimilarCard(
    /** The similar card. */
    val card: CardSummary,
    /** How similar the two cards' words are, above 0 and at most 1: the cosine of their word counts, rarer words weighing more. The same whichever of the two is asked about. */
    val score: Double,
    /** Up to five words the two share, as the card asked about writes them, those that counted most first. Never only stopwords. */
    val shared: List<String>,
)

/** Cards similar to one card, best first. */
data class SimilarCards(
    /** The primary subtag the cards were tokenised with, or null for none. */
    val language: String? = null,
    /** Holder's version of finding similar cards. Raised when the same cards may give another answer. */
    val version: Int,
    /** How many live cards the project has, as term statistics report it. */
    val liveCards: Long,
    /** How many of them could be found, and rarity was measured across, as term statistics report it. */
    val countedCards: Long,
    /** Whether every live card was counted and nothing stopped the comparison early. When false, ask again. It doesn't promise that no closer card exists. */
    val complete: Boolean,
    /** The similar cards, highest score first; equal scores by card ID. */
    val cards: List<SimilarCard>,
)

/** A tag the project already uses that the card's text mentions, or that similar cards carry. */
data class SuggestedTag(
    /** The tag, in full, such as garden/roses. */
    val tag: String,
    /** How it was found: vocabulary, by matching the card's words against the project's tags; similar, only because similar cards carry it. */
    val foundBy: SuggestedTagFoundBy,
    /** Whether the words matched as written, ignoring case; false when only their stems did, or the card doesn't mention it. */
    val exact: Boolean,
    /** How strongly the card mentions it, below 1; 0 when it doesn't. */
    val score: Double,
    /** Where the card's title mentions it, in order. */
    val title: List<Span>,
    /** Where the card's body mentions it, in order. */
    val body: List<Span>,
    /** The similar cards that carry it, most similar first, when enough do to count for the tag; otherwise empty. Never empty when found_by is similar. */
    val similarCards: List<CardSummary>,
)

/** Another live card in the project whose title the card's text mentions. */
data class SuggestedLink(
    /** The card to link to. */
    val card: CardSummary,
    /** Whether another live card in the project has the same title, ignoring case: show where each one is before linking. */
    val ambiguous: Boolean,
    /** How it was found: vocabulary, by matching the card's words against the project's titles. */
    val foundBy: SuggestedLinkFoundBy,
    /** Whether the words matched as written, ignoring case; false when only their stems did. */
    val exact: Boolean,
    /** How strongly the card mentions it, above 0 and below 1. For ordering within one result: exact matches come first, then by score. */
    val score: Double,
    /** Where the card's title mentions it, in order. */
    val title: List<Span>,
    /** Where the card's body mentions it, in order. */
    val body: List<Span>,
)

/** Tags and links to suggest for a card, best first. Suggestions are never stored. */
data class CardConnections(
    /** The primary subtag the card and its project's vocabulary were tokenised with, or null. */
    val language: String? = null,
    /** Holder's version of suggesting connections. Raised when the same cards may give another answer. */
    val version: Int,
    /** How many live cards the project has, as term statistics report it. */
    val liveCards: Long,
    /** How many of them rarity was measured across, as term statistics report it. */
    val countedCards: Long,
    /** Whether the card was checked against every tag and title, and rarity and similar cards cover every live card. When false, ask again: once people's work is done, or for more cards. */
    val complete: Boolean,
    /** Tags the card doesn't carry yet, best first: those the card mentions and similar cards carry, then those its title mentions exactly, then the rest similar cards carry, then the rest it mentions. */
    val tags: List<SuggestedTag>,
    /** Cards it doesn't link to yet, best first. */
    val links: List<SuggestedLink>,
)

/** Terms to count across one project's cards, in one language. */
data class TermStatisticsRequest(
    /** The project whose cards to count. */
    val projectId: String,
    /** The language to tokenise the cards with, or null to tokenise them without one. Counts are kept by the primary subtag, so en and en-GB share them. Required: the caller chooses. */
    val language: String? = null,
    /** At most 1,000 terms, together at most 64 KiB, as tokenize's stems scheme normalises them: lookups are exact. */
    val terms: List<String>,
    /** How long to spend counting cards that changed, in milliseconds. At least one card is counted, and a call may pass its budget by one card's counting and one save. A caller that must keep other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With 0, nothing is counted and nothing is written, for a caller that may not write: counts that are behind, or were never made, are incomplete. */
    val budgetMs: Int = 2000,
)

/** A card to find keyphrases in, weighed against its project. */
data class CardKeyphrasesRequest(
    /** The card's project. */
    val projectId: String,
    /** The card. */
    val cardId: String,
    /** The card's language, or null to read it without one. Required: the caller chooses. */
    val language: String? = null,
    /** The most phrases to return. */
    val limit: Int = 10,
    /** The most words in a phrase. */
    val maxWords: Int = 3,
    /** How long to spend counting the project's cards that changed, as get_term_statistics does, in milliseconds. At least one card is counted, and a call may pass its budget by one card's counting and one save. A caller that must keep other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With 0, nothing is counted and nothing is written, for a caller that may not write: counts that are behind, or were never made, are incomplete. */
    val budgetMs: Int = 2000,
)

/** A card to find similar cards to, within its project. */
data class SimilarCardsRequest(
    /** The card's project. */
    val projectId: String,
    /** The card. */
    val cardId: String,
    /** The card's language, or null to read it without one. Required: the caller chooses. */
    val language: String? = null,
    /** The most cards to return. */
    val limit: Int = 10,
    /** How long to spend counting the project's changed cards, in milliseconds, as get_card_keyphrases does: with 0, nothing is counted and nothing is written. Comparing cards isn't budgeted, but stops early while people's work is waiting. */
    val budgetMs: Int = 2000,
)

/** A card to suggest tags and links for, from its project's own vocabulary. */
data class CardConnectionsRequest(
    /** The card's project. */
    val projectId: String,
    /** The card. */
    val cardId: String,
    /** The card's language, or null to read it without one. Required: the caller chooses. */
    val language: String? = null,
    /** The most tags, and the most links, to suggest. */
    val limit: Int = 10,
    /** How long to spend counting the project's changed cards, in milliseconds, as get_card_keyphrases does: with 0, nothing is counted and nothing is written. Matching isn't budgeted: it starts afresh each call, so a budget would keep a large project from ever being matched in full. It stops early, between batches of tags and titles, only while people's work is waiting. */
    val budgetMs: Int = 2000,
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
     * are read, so a read may take a while after many changes. It stops counting when its
     * budget runs out, two seconds unless asked for less, and says so; the work done is kept.
     */
    external fun getTermStatistics(
        contextHandle: Long,
        request: TermStatisticsRequest,
    ): TermStatistics

    /**
     * Find the phrases that best say what a card is about, among its project's cards.
     * Reads the card's title and body as search indexes them, the body as Markdown and the title
     * weighed as a top heading, and finds phrases as extract_keyphrases does. Each word then
     * counts for more the rarer it is across the project's cards, by term statistics: a word
     * on every card says little about this one. Rarity covers the cards counted so far, as
     * get_term_statistics counts them. A missing or trashed card is not found.
     */
    external fun getCardKeyphrases(
        contextHandle: Long,
        request: CardKeyphrasesRequest,
    ): CardKeyphrases

    /**
     * Find cards similar to a card among its project's cards.
     * Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
     * them, words rarer in the project weighing more. Tags listed in a card's front matter don't
     * count. Every card returned shares a telling word with this one, but they are not promised
     * to be the most similar in the project: in a large one, a closer card may be missed. How
     * cards are found may change between versions. AI cards and threads are not returned, as in the
     * main lists, but this card may be one. A missing or trashed card is not found.
     */
    external fun findSimilarCards(
        contextHandle: Long,
        request: SimilarCardsRequest,
    ): SimilarCards

    /**
     * Suggest tags and links for a card from its project's own tags and card titles.
     * Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
     * scheme, run as a project tag's words or another live card's title does, next to each
     * other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last part, split at - and _; a title has
     * at most eight words. Words within the card's own tags are left out, as are tags it
     * carries, itself, and cards it already links to. A title of one word matches only as
     * written, ignoring case. Exact matches come first, then those whose words are rarer across
     * the project, by term statistics, and that occur more often and earlier, the title
     * counting three times.
     *
     * Tags that similar cards carry are suggested too, whether or not the card mentions them.
     * Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
     * must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
     * counted. A missing or trashed card is not found.
     */
    external fun suggestCardConnections(
        contextHandle: Long,
        request: CardConnectionsRequest,
    ): CardConnections
}
