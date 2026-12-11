"""Resolve a card's ID prefix or title within a project and deletion scope."""

from typing import Annotated, Literal

from authoring import MISSING, Field, Int32, Record, Timestamp

from ..projects.ids import ProjectId
from .models import CardId


class CardReferenceResolveRequest(Record):
    """A reference to resolve among one project's cards."""

    project_id: ProjectId
    """The project to search."""
    reference: Annotated[str, Field(min_length=1)]
    """A full canonical UUID, eligible UUID prefix, or card title. A title matches exactly first, then ignoring case:
    full Unicode case folding with canonical normalisation, so "straße" finds "Strasse"."""
    scope: Literal["live", "trashed", "either"]
    """Which cards may match."""


class CardReferenceCandidate(Record):
    """A card that matches a reference."""

    card_id: CardId
    """The card's canonical full UUID."""
    title: str
    """The card's title."""
    deleted_at: Timestamp | None
    """When the card entered Trash, or null while live."""


class CardReferenceResolveData(Record):
    """A resolved, ambiguous, or absent card reference."""

    status: Literal["resolved", "ambiguous", "not_found"]
    """The resolution outcome."""
    match_kind: str | MISSING = MISSING
    """How a reference matched: full_id, id_prefix, exact_title or title_ignoring_case. Absent when no card matched."""
    card: CardReferenceCandidate | MISSING = MISSING
    """The matching card for a resolved reference."""
    candidates: list[CardReferenceCandidate] | MISSING = MISSING
    """Two candidate cards for an ambiguous reference."""


class CardReferenceCandidatesRequest(Record):
    """Request a page of live matches for an ambiguous card reference."""

    project_id: ProjectId
    """The project to search."""
    reference: Annotated[str, Field(min_length=1)]
    """The reference originally passed to the resolver."""
    match_kind: Literal["id_prefix", "exact_title", "title_ignoring_case"]
    """The winning match kind returned by the resolver."""
    limit: Annotated[Int32, Field(ge=1, le=50)] = 8
    """The maximum number of candidates on this page."""
    offset: Annotated[Int32, Field(ge=0)] = 0
    """The number of matching cards to skip."""


class CardReferenceCandidatePage(Record):
    """Live candidates ordered by full card ID."""

    candidates: list[CardReferenceCandidate]
    """The matching cards on this page."""
    next_offset: Annotated[Int32, Field(ge=1)] | MISSING = MISSING
    """Offset for the next page, absent when there are no more matches."""
