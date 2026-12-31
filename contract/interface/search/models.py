"""Relevance-ranked matches from a project's full-text index."""

from typing import Annotated, Literal

from authoring import Field, Float64, Int32, Int64, Record, Timestamp

from ..cards.models import CardId, CardSummary, Tag
from ..projects.ids import ProjectId
from ..text.models import Span


class SearchCard(Record):
    """A card matching a full-text query."""

    card_id: str
    """The matching card's ID."""
    title: str
    """The card's current title."""
    updated_at: Timestamp
    """When the card was last updated."""
    created_at: Timestamp
    """When the card was created."""
    snippet: str
    """A highlighted excerpt from the match."""
    rank: Float64
    """The FTS relevance score; lower scores rank first."""
    card_type: str | None
    """What kind of card this is, as on the card: null for a plain card."""


class SearchMessage(Record):
    """An AI message matching a full-text query."""

    message_id: str
    """The matching message's ID."""
    created_at: Timestamp
    """When the message was created."""
    snippet: str
    """A highlighted excerpt from the match."""
    rank: Float64
    """The FTS relevance score; lower scores rank first."""


class SearchPdfPage(Record):
    """The location of a match in an attached PDF."""

    asset_id: str
    """The attached PDF's asset ID."""
    filename: str
    """The original filename of the PDF."""
    page_number: Annotated[Int32, Field(ge=1)]
    """The one-based page position in the PDF."""


class SearchResource(Record):
    """A resource matching a full-text query."""

    resource_id: str
    """The matching resource's ID."""
    label: str
    """The resource's current label."""
    snippet: str
    """A highlighted excerpt from the match."""
    rank: Float64
    """The FTS relevance score. Lower scores rank first."""


class SearchTextRange(Record):
    """A matched range in plain UTF-8 text."""

    start_byte: Annotated[Int32, Field(ge=0)]
    """The inclusive byte offset of the match."""
    end_byte: Annotated[Int32, Field(ge=1)]
    """The exclusive byte offset of the match."""


class SearchPdfMatch(Record):
    """A page matching either saved extracted text or a saved translation."""

    resource_id: str
    """The resource carrying the PDF attachment."""
    label: str
    """The resource's current label."""
    snippet: str
    """A plain-text excerpt from the page."""
    rank: Float64
    """The FTS relevance score. Lower scores rank first."""
    pdf_page: SearchPdfPage
    """The attachment and page of the match."""
    extraction_id: Annotated[str, Field(min_length=1)]
    """The saved extraction that matched or served as the source for the translation."""
    page_text_sha256: Annotated[str, Field(min_length=64, max_length=64)]
    """The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex."""
    translation_id: Annotated[str, Field(min_length=1)] | None = None
    """The saved translation that matched, if the query matched translated text."""
    attachment_sha256: Annotated[str, Field(min_length=64, max_length=64)] | None = None
    """The plaintext hash of the PDF attachment at the time of the match."""
    snippet_ranges: list[SearchTextRange]
    """The matched ranges in the excerpt, in order without overlaps."""
    page_match_ranges: list[SearchTextRange]
    """The matched ranges in the full page identified by page_text_sha256, in order without overlaps."""


class TermStatisticsRequest(Record):
    """Terms to count across one project's cards, in one language."""

    project_id: ProjectId
    """The project whose cards to count."""
    language: Annotated[str, Field(min_length=1)] | None
    """The language to tokenise the cards with, or null to tokenise them without one. Counts are
    kept by the primary subtag, so en and en-GB share them. Required: the caller chooses."""
    terms: Annotated[list[str], Field(max_length=1000)]
    """At most 1,000 terms, together at most 64 KiB, as tokenize's stems scheme normalises them:
    lookups are exact."""
    budget_ms: Annotated[Int32, Field(ge=0, le=2000)] = 2000
    """How long to spend counting cards that changed, in milliseconds. At least one card is counted,
    and a call may pass its budget by one card's counting and one save. A caller that must keep
    other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With
    0, nothing is counted and nothing is written, for a caller that may not write: counts that
    are behind, or were never made, are incomplete."""


class TermStatistic(Record):
    """How often one term occurs across the counted cards."""

    term: str
    """The term asked for."""
    cards: Int64
    """How many counted cards contain it, 0 when none do."""
    occurrences: Int64
    """How many times it occurs in them altogether."""


class TermStatistics(Record):
    """Word and number counts across a project's live cards, by their stems scheme forms."""

    language: str | None
    """The primary subtag the cards were tokenised with, or null for none."""
    segmenter: Annotated[str, Field(min_length=1)]
    """What divided the text, as tokenize reports it."""
    stemmer: Annotated[str, Field(min_length=1)] | None
    """The stemmer used, as tokenize reports it, or null when there was none."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of its schemes, as tokenize reports it."""
    unicode_version: Annotated[str, Field(min_length=1)]
    """The Unicode version core's character data follows."""
    live_cards: Annotated[Int64, Field(ge=0)]
    """How many live cards the project has."""
    counted_cards: Annotated[Int64, Field(ge=0)]
    """How many of them the totals describe. Every total covers exactly these cards."""
    distinct_terms: Annotated[Int64, Field(ge=0)]
    """How many different terms the counted cards hold."""
    occurrences: Annotated[Int64, Field(ge=0)]
    """How many terms the counted cards hold altogether."""
    complete: bool
    """Whether every live card was counted as it stands. False when counting ran out of time or a
    card changed meanwhile: ask again to count the rest, and until then a zero may only mean not
    counted yet. While cards that have left, such as trashed ones, are still being removed, every
    count is zero: the counted cards are always live ones."""
    terms: list[TermStatistic]
    """Each term asked for, in the same order."""


class CardKeyphrasesRequest(Record):
    """A card to find keyphrases in, weighed against its project."""

    project_id: ProjectId
    """The card's project."""
    card_id: CardId
    """The card."""
    language: Annotated[str, Field(min_length=1)] | None
    """The card's language, or null to read it without one. Required: the caller chooses."""
    limit: Annotated[Int32, Field(ge=1, le=100)] = 10
    """The most phrases to return."""
    max_words: Annotated[Int32, Field(ge=1, le=5)] = 3
    """The most words in a phrase."""
    budget_ms: Annotated[Int32, Field(ge=0, le=2000)] = 2000
    """How long to spend counting the project's cards that changed, as get_term_statistics does, in milliseconds. At least one card is counted,
    and a call may pass its budget by one card's counting and one save. A caller that must keep
    other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With
    0, nothing is counted and nothing is written, for a caller that may not write: counts that
    are behind, or were never made, are incomplete."""


class CardKeyphrase(Record):
    """One phrase that says what a card is about."""

    text: str
    """The phrase as written most often, its words joined by single spaces: what to show people,
    never a stem."""
    key: str
    """The phrase's words as tokenize's stems scheme normalises them, joined by single spaces."""
    score: Float64
    """How well the phrase describes the card, above 0 and below 1, higher being better.
    Comparable within one result, not across cards."""
    title: list[Span]
    """Where the phrase occurs in the card's title, in order."""
    body: list[Span]
    """Where the phrase occurs in the card's body, in order."""


class CardKeyphrases(Record):
    """The best phrases of one card, best first."""

    language: str | None
    """The primary subtag the card and the project's cards were tokenised with, or null for none."""
    stemmer: Annotated[str, Field(min_length=1)] | None
    """The code that chose the stemmer keys use, as tokenize's stems scheme reports it."""
    stopwords: Annotated[str, Field(min_length=1)] | None
    """The stopword list phrases may not begin or end with, as tokenize's stems scheme reports it."""
    segmenter: Annotated[str, Field(min_length=1)]
    """What divided the text, as segment reports it."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of keyphrase extraction, as extract_keyphrases reports it."""
    text_version: Annotated[Int32, Field(ge=1)]
    """The version of the stems scheme keys come from, as tokenize reports it."""
    unicode_version: Annotated[str, Field(min_length=1)]
    """The Unicode version core's character data follows."""
    live_cards: Annotated[Int64, Field(ge=0)]
    """How many live cards the project has, as term statistics report it."""
    counted_cards: Annotated[Int64, Field(ge=0)]
    """How many of them rarity was measured across, as term statistics report it."""
    complete: bool
    """Whether every live card was counted, as term statistics report it. When false, ask again for
    rarity across more of the project."""
    keyphrases: list[CardKeyphrase]
    """The phrases, best first; equal scores in text order."""


class SimilarCardsRequest(Record):
    """A card to find similar cards to, within its project."""

    project_id: ProjectId
    """The card's project."""
    card_id: CardId
    """The card."""
    language: Annotated[str, Field(min_length=1)] | None
    """The card's language, or null to read it without one. Required: the caller chooses."""
    limit: Annotated[Int32, Field(ge=1, le=50)] = 10
    """The most cards to return."""
    budget_ms: Annotated[Int32, Field(ge=0, le=2000)] = 2000
    """How long to spend counting the project's changed cards, in milliseconds, as
    get_card_keyphrases does: with 0, nothing is counted and nothing is written. Comparing cards
    isn't budgeted, but stops early while people's work is waiting."""


class SimilarCard(Record):
    """Another live card in the project that shares telling words with the card."""

    card: CardSummary
    """The similar card."""
    score: Float64
    """How similar the two cards' words are, above 0 and at most 1: the cosine of their word
    counts, rarer words weighing more. The same whichever of the two is asked about."""
    shared: Annotated[list[str], Field(min_length=1, max_length=5)]
    """Up to five words the two share, as the card asked about writes them, those that counted most
    first. Never only stopwords."""


class SimilarCards(Record):
    """Cards similar to one card, best first."""

    language: str | None
    """The primary subtag the cards were tokenised with, or null for none."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of finding similar cards. Raised when the same cards may give another
    answer."""
    live_cards: Annotated[Int64, Field(ge=0)]
    """How many live cards the project has, as term statistics report it."""
    counted_cards: Annotated[Int64, Field(ge=0)]
    """How many of them could be found, and rarity was measured across, as term statistics report
    it."""
    complete: bool
    """Whether every live card was counted and nothing stopped the comparison early. When false,
    ask again. It doesn't promise that no closer card exists."""
    cards: list[SimilarCard]
    """The similar cards, highest score first; equal scores by card ID."""


class CardConnectionsRequest(Record):
    """A card to suggest tags and links for, from its project's own vocabulary."""

    project_id: ProjectId
    """The card's project."""
    card_id: CardId
    """The card."""
    language: Annotated[str, Field(min_length=1)] | None
    """The card's language, or null to read it without one. Required: the caller chooses."""
    limit: Annotated[Int32, Field(ge=1, le=50)] = 10
    """The most tags, and the most links, to suggest."""
    budget_ms: Annotated[Int32, Field(ge=0, le=2000)] = 2000
    """How long to spend counting the project's changed cards, in milliseconds, as
    get_card_keyphrases does: with 0, nothing is counted and nothing is written. Matching isn't
    budgeted: it starts afresh each call, so a budget would keep a large project from ever being
    matched in full. It stops early, between batches of tags and titles, only while people's
    work is waiting."""


class SuggestedTag(Record):
    """A tag the project already uses that the card's text mentions, or that similar cards carry."""

    tag: Tag
    """The tag, in full, such as garden/roses."""
    found_by: Literal["vocabulary", "similar"]
    """How it was found: vocabulary, by matching the card's words against the project's tags;
    similar, only because similar cards carry it."""
    exact: bool
    """Whether the words matched as written, ignoring case; false when only their stems did, or
    the card doesn't mention it."""
    score: Float64
    """How strongly the card mentions it, below 1; 0 when it doesn't."""
    title: list[Span]
    """Where the card's title mentions it, in order."""
    body: list[Span]
    """Where the card's body mentions it, in order."""
    similar_cards: Annotated[list[CardSummary], Field(max_length=10)]
    """The similar cards that carry it, most similar first, when enough do to count for the tag;
    otherwise empty. Never empty when found_by is similar."""


class SuggestedLink(Record):
    """Another live card in the project whose title the card's text mentions."""

    card: CardSummary
    """The card to link to."""
    ambiguous: bool
    """Whether another live card in the project has the same title, ignoring case: show where
    each one is before linking."""
    found_by: Literal["vocabulary"]
    """How it was found: vocabulary, by matching the card's words against the project's titles."""
    exact: bool
    """Whether the words matched as written, ignoring case; false when only their stems did."""
    score: Float64
    """How strongly the card mentions it, above 0 and below 1. For ordering within one result:
    exact matches come first, then by score."""
    title: list[Span]
    """Where the card's title mentions it, in order."""
    body: list[Span]
    """Where the card's body mentions it, in order."""


class CardConnections(Record):
    """Tags and links to suggest for a card, best first. Suggestions are never stored."""

    language: str | None
    """The primary subtag the card and its project's vocabulary were tokenised with, or null."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of suggesting connections. Raised when the same cards may give another
    answer."""
    live_cards: Annotated[Int64, Field(ge=0)]
    """How many live cards the project has, as term statistics report it."""
    counted_cards: Annotated[Int64, Field(ge=0)]
    """How many of them rarity was measured across, as term statistics report it."""
    complete: bool
    """Whether the card was checked against every tag and title, and rarity and similar cards cover
    every live card. When false, ask again: once people's work is done, or for more cards."""
    tags: list[SuggestedTag]
    """Tags the card doesn't carry yet, best first: those the card mentions and similar cards
    carry, then those its title mentions exactly, then the rest similar cards carry, then the rest it mentions."""
    links: list[SuggestedLink]
    """Cards it doesn't link to yet, best first."""
