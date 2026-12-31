"""Search operations."""

from typing import Annotated

from fastapi import Body, Query

from authoring import Contract, Field, Int32, McpTool, ProjectAuthority
from authoring.routes import ResourceOperation

from ..cards.models import Card, CardSummary
from ..errors import NotFound
from ..projects.ids import ProjectId
from ..resources.models import Resource
from .models import (
    CardConnections,
    CardConnectionsRequest,
    CardKeyphrases,
    CardKeyphrasesRequest,
    SearchCard,
    SearchMessage,
    SearchPdfMatch,
    SearchResource,
    SimilarCards,
    SimilarCardsRequest,
    TermStatistics,
    TermStatisticsRequest,
)


def register(contract: Contract) -> None:
    contract.resource(
        Card,
        "search",
        match=SearchCard,
        query_description="An SQLite FTS5 query for card titles and bodies.",
        doc="Search a project's cards, ordered by relevance, best first.",
    )

    @contract.core_operation()
    def search_attachment_cards(
        project_id: ProjectId,
        q: Annotated[str, Field(min_length=1, description="An SQLite FTS5 query for attachment text.")],
        limit: Annotated[Int32, Field(ge=1)] = 20,
        offset: Annotated[Int32, Field(ge=0)] = 0,
    ) -> list[SearchCard]:
        """Find live cards by their attached image and PDF text, once per card, best match first."""

    @contract.core_operation()
    def search_cards_by_exact_title(
        project_id: ProjectId,
        title: Annotated[str, Field(min_length=1, description="The literal, case-sensitive card title.")],
        limit: Annotated[Int32, Field(ge=1)] = 20,
        offset: Annotated[Int32, Field(ge=0)] = 0,
    ) -> list[CardSummary]:
        """Find live cards with exactly this title, ordered by card ID."""

    @contract.route("GET", "/search/ai",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    resource_operation=ResourceOperation("AiMessage", "message_id", "searchable", "search"))
    def search_ai_messages(
        project_id: Annotated[ProjectId, Query(description="The project to search.")],
        q: Annotated[str, Query(min_length=1, description="An SQLite FTS5 query for AI message content.")],
        limit: Annotated[Int32, Query(ge=1)] = 20,
        offset: Annotated[Int32, Query(ge=0)] = 0,
    ) -> list[SearchMessage]:
        """Search a project's AI messages, ordered by relevance, best first."""


    contract.resource(
        Resource,
        "search",
        match=SearchResource,
        query_description="An SQLite FTS5 query for resource labels, types, and metadata.",
        doc="Search a project's resources, ordered by relevance, best first.",
    )


    @contract.route("GET", "/search/pdf-pages", authority=ProjectAuthority("read"))
    def search_pdf_pages(
        project_id: Annotated[ProjectId, Query(description="The project to search.")],
        q: Annotated[str, Query(min_length=1, description="An SQLite FTS5 query applied to each PDF page.")],
        limit: Annotated[Int32, Query(ge=1)] = 20,
        offset: Annotated[Int32, Query(ge=0)] = 0,
    ) -> list[SearchPdfMatch]:
        """Search extracted and translated PDF pages in a project, ordered by relevance, best first."""

    @contract.route("POST", "/search/term-statistics",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound],
                    mcp=McpTool(description_note="Terms are compared exactly, as tokenize's stems scheme gives them."))
    def get_term_statistics(
        request: Annotated[TermStatisticsRequest, Body()],
    ) -> TermStatistics:
        """Count how often terms occur across a project's live cards.

        Counts words and numbers in each card's title and body, as search indexes them, by the
        forms tokenize's stems scheme gives them in the language; stopwords are counted too.
        Counts are kept on this device, never in project files, and brought up to date as they
        are read, so a read may take a while after many changes. It stops counting when its
        budget runs out, two seconds unless asked for less, and says so; the work done is kept.
        """

    @contract.route("POST", "/search/card-keyphrases",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound],
                    mcp=McpTool(description_note="Keys compare with term statistics' terms."))
    def get_card_keyphrases(
        request: Annotated[CardKeyphrasesRequest, Body()],
    ) -> CardKeyphrases:
        """Find the phrases that best say what a card is about, among its project's cards.

        Reads the card's title and body as search indexes them, the body as Markdown and the title
        weighed as a top heading, and finds phrases as extract_keyphrases does. Each word then
        counts for more the rarer it is across the project's cards, by term statistics: a word
        on every card says little about this one. Rarity covers the cards counted so far, as
        get_term_statistics counts them. A missing or trashed card is not found.
        """

    @contract.route("POST", "/search/similar-cards",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound],
                    mcp=McpTool(description_note="Finds similar cards, not necessarily the closest ones."))
    def find_similar_cards(
        request: Annotated[SimilarCardsRequest, Body()],
    ) -> SimilarCards:
        """Find cards similar to a card among its project's cards.

        Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
        them, words rarer in the project weighing more. Tags listed in a card's front matter don't
        count. Every card returned shares a telling word with this one, but they are not promised
        to be the most similar in the project: in a large one, a closer card may be missed. How
        cards are found may change between versions. AI cards and threads are not returned, as in the
        main lists, but this card may be one. A missing or trashed card is not found.
        """

    @contract.route("POST", "/search/card-connections",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound],
                    mcp=McpTool(description_note="Accept a suggestion with add_card_tag, or add_card_link with if_absent."))
    def suggest_card_connections(
        request: Annotated[CardConnectionsRequest, Body()],
    ) -> CardConnections:
        """Suggest tags and links for a card from its project's own tags and card titles.

        Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
        scheme, run as a project tag's words or another live card's title does, next to each
        other within a sentence. AI cards and threads are not suggested as links. A tag's words are its last part, split at - and _; a title has
        at most eight words. Words within the card's own tags are left out, as are tags it
        carries, itself, and cards it already links to. A title of one word matches only as
        written, ignoring case. Exact matches come first, then those whose words are rarer across
        the project, by term statistics, and that occur more often and earlier, the title
        counting three times.

        Tags that similar cards carry are suggested too, whether or not the card mentions them.
        Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
        must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
        counted. A missing or trashed card is not found.
        """
