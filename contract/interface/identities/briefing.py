"""A bounded view of the evidence about one person in one project."""

from authoring import Record, Timestamp

from ..cards.models import CardId
from ..milestones.models import Milestone
from ..projects.ids import ProjectId
from ..resources.models import ResourceId
from .models import ClaimId, IdentityId


class BriefingCard(Record):
    """One live card link, including the recorded reason for showing the card."""

    card_id: CardId
    """Open this card in the briefing's project."""
    title: str
    """The card title."""
    role: str
    """The link kind as recorded, such as mentions or authored_by."""
    updated_at: Timestamp
    """When the card changed. This says nothing about when the people met."""


class BriefingResource(Record):
    """One unwithdrawn assertion about a person and a Resource, including correspondence."""

    resource_id: ResourceId
    """Open this Resource in the briefing's project."""
    label: str
    """The Resource label."""
    claim_id: ClaimId
    """Open this claim to check its source, attribution and validity."""
    role: str
    """The recorded relationship property, such as sender or recipient."""
    updated_at: Timestamp
    """When the Resource changed. Delivery and reading status are unknown."""


class IdentityBriefing(Record):
    """Evidence about a person, with independent limits for each section."""

    project_id: ProjectId
    """The project in which every source ID must be opened."""
    identity_id: IdentityId
    """The person the briefing concerns."""
    viewer_id: IdentityId | None
    """The explicitly requested other person, or null for any counterpart."""
    recent_cards: list[BriefingCard]
    """Live links by card update descending, then card ID and link kind."""
    recent_resources: list[BriefingResource]
    """Resource claims by Resource update descending, then Resource ID and claim ID."""
    recorded_days: list[Milestone]
    """Meetings with an occurred day, latest matching day first."""
    recorded_instants: list[Milestone]
    """Meetings with an occurred instant, latest matching instant first."""
    unconfirmed_days: list[Milestone]
    """Outstanding meetings with a start day before the as_of day, latest matching day first."""
    unconfirmed_instants: list[Milestone]
    """Outstanding meetings with a start instant before as_of, latest matching instant first."""
    upcoming_days: list[Milestone]
    """Outstanding meetings with a start day, earliest matching day first."""
    upcoming_instants: list[Milestone]
    """Outstanding meetings with a start instant, earliest matching instant first."""
    responsible: list[Milestone]
    """Open work this person owes, newest creation first. The viewer, if supplied, is promised_to."""
    promised_to: list[Milestone]
    """Open work promised to this person, newest creation first. The viewer, if supplied, is responsible."""
    more: list[str]
    """Names of sections with omitted results. Increase limit or use the underlying reads to explore further."""
