"""Milestones operations."""

from typing import Annotated, Literal

from fastapi import Path, Query

from authoring import Contract, Field, Int32, McpTool, ProjectAuthority, Timestamp

from ..errors import DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..identities.models import IdentityId
from ..pagination.models import Page
from ..projects.ids import ProjectId
from .models import Calendar, Day, Milestone, MilestoneRole, MilestoneText


def register(contract: Contract) -> None:
    contract.resource(
        Milestone,
        "list",
        name="list_card_milestones",
        doc="""List a card's milestones.

        By when they were made, then by ID. A card in the trash or in another project is not found.
        """,
        errors=[NotFound],
    )

    contract.resource(
        Milestone,
        "create",
        name="add_card_milestone",
        doc="""Put a milestone on a card.

        The milestone gets a new ID. Each date must be a real day or instant. Use a person from the card's project
        for each role. Repeating a person and role pair is invalid. A card in the trash or a card or person in
        another project is not found.
        """,
        mcp=McpTool(receipt_fields=("card_id", "milestone_id")),
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
        body="milestone",
    )

    contract.resource(
        Milestone,
        "update",
        name="update_card_milestone",
        doc="""Change a milestone.

        Each field left out keeps its value, and an update that changes nothing writes nothing. Each date must be a
        real day or instant. Supplied people must exist in the card's project. Supply the full list of roles to
        correct them. A card in the trash or in another project is not found, and neither is a milestone that is
        not on the card.
        """,
        mcp=McpTool(destructive=True),
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
    )

    contract.resource(
        Milestone,
        "delete",
        name="remove_card_milestone",
        doc="""Take a milestone off a card.

        Returns the card's remaining milestones, as list_card_milestones lists them. A card without the milestone is
        left as it is. A card in the trash or in another project is not found.
        """,
        returns=list[Milestone],
        authority=ProjectAuthority("write"),
        mcp=McpTool(destructive=True, idempotent=True),
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
    )


    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}/milestones",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_identity_milestones(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        role: Annotated[Literal["any", "participant", "responsible", "promised_to"],
                        Query(description="This person's role on the milestone.")] = "any",
        counterpart_id: Annotated[IdentityId | None, Query(
            description="Another person on the same milestone. Requires a specific role.")] = None,
        outcome: Annotated[Literal["any", "outstanding", "completed", "cancelled", "skipped"],
                           Query(description="The recorded outcome, independent of dates.")] = "any",
        kind: Annotated[MilestoneText | None, Query(description="Exact milestone kind.")] = None,
        date_role: Annotated[MilestoneRole | None, Query(description="Require this date role, such as due or occurred.")] = None,
        first_day: Annotated[Day | None, Query(description="Earliest calendar day, inclusive.")] = None,
        last_day: Annotated[Day | None, Query(description="Latest calendar day, inclusive.")] = None,
        first_instant: Annotated[Timestamp | None, Query(description="Earliest Unix second, inclusive.")] = None,
        last_instant: Annotated[Timestamp | None, Query(description="Latest Unix second, inclusive.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue with the same people and filters.")] = None,
    ) -> Page[Milestone]:
        """List a person's milestones on live cards in this project, including undated commitments.

        Use responsible for what this person owes and promised_to for what they are waiting for.
        A counterpart must have the opposite role, or also be a participant for a participant search.
        Participation alone implies no promise. Both people must exist in the project.

        A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
        open. A search by day leaves out dates with a time, and a search by instant leaves out dates without one.
        To find the latest of all, such as when two people last met, do both searches and compare.
        With bounds, order by the latest matching value first, otherwise by newest creation first.
        Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source IDs.
        Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.
        """


    @contract.route("GET", "/projects/{project_id}/milestones/days",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_milestones_by_day(
        project_id: Annotated[ProjectId, Path()],
        first_day: Annotated[Day, Query()],
        last_day: Annotated[Day, Query()],
        role: Annotated[MilestoneRole | None, Query(description="Only dates with this role; omit for any.")] = None,
    ) -> list[Milestone]:
        """List a project's milestones with a day in a range.

        The range holds first_day, last_day and the days between; it is empty when first_day is after last_day. A
        milestone is listed once, by its first day in the range and then by ID. Milestones on cards in the trash are
        left out.
        """


    @contract.route("GET", "/projects/{project_id}/milestones/instants",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_milestones_by_instant(
        project_id: Annotated[ProjectId, Path()],
        first_instant: Annotated[Timestamp, Query()],
        last_instant: Annotated[Timestamp, Query()],
        role: Annotated[MilestoneRole | None, Query(description="Only dates with this role; omit for any.")] = None,
    ) -> list[Milestone]:
        """List a project's milestones with an instant in a range.

        The range holds first_instant, last_instant and the instants between; it is empty when first_instant is after
        last_instant. A milestone is listed once, by its first instant in the range and then by ID. Milestones on cards
        in the trash are left out.
        """


    @contract.route("GET", "/projects/{project_id}/calendar",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_calendar(
        project_id: Annotated[ProjectId, Path()],
        first_day: Annotated[Day, Query()],
        last_day: Annotated[Day, Query()],
        time_zone: Annotated[Annotated[str, Field(min_length=1)] | None, Query(
            description="The zone the days are in, such as Europe/London; omit for this device's zone.")] = None,
        include_cards: Annotated[bool, Query(
            description="Whether to list the cards made and changed in the window; false for milestones only.")] = True,
    ) -> Calendar:
        """What happens in a project over a window of days in a time zone.

        The window runs from the start of first_day to the end of last_day in the zone, so it is empty when first_day is
        after last_day. A milestone is in it when one of its days is in the days, or one of its instants falls in the
        window; a day has no time zone, so it is compared with the days, never turned into an instant. Cards are made and
        changed at instants. Core works out the window's instants from the zone, across daylight-saving changes, so every
        client gets the same answer. An unknown zone is an invalid argument. With include_cards false, created_cards and
        updated_cards are empty, for a client that wants only the milestones over a long window.
        """
