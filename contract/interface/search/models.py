"""Relevance-ranked matches from a project's full-text index."""

from typing import Annotated

from authoring import Field, Float64, Int32, Record, Timestamp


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
