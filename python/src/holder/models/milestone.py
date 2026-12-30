"""Card milestones with ordered, labelled calendar days and instants."""

from __future__ import annotations

from dataclasses import dataclass, field, fields
from datetime import date, datetime, timedelta
from functools import cached_property
from typing import TYPE_CHECKING, Any, Literal, Self, override

from .._workspace_adapters import (
    MilestoneCreateBody,
    MilestoneUpdateBody,
    milestones_by_day_route,
    milestones_by_instant_route,
    read_card_milestones,
    write_card_milestone_create,
    write_card_milestone_delete,
    write_card_milestone_update,
)
from ..collections import Collection
from ..exceptions import NotFoundError, ProtocolError
from ..generated.api.default import (
    get_projects_project_id_identities_identity_id_milestones as identity_milestones_route,
)
from ..generated.models import (
    GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome as QueryOutcome,
)
from ..generated.models import (
    GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole as QueryRole,
)
from ..generated.models import MilestoneDate as MilestoneDateValue
from ..generated.models import MilestonePerson as MilestonePersonValue
from ..generated.models import (
    MilestonePersonRole,
    MilestoneResolution,
    MilestoneResolutionOutcome,
)
from ..generated.types import UNSET, Unset

if TYPE_CHECKING:
    from .card import Card
    from .project import Project


@dataclass(frozen=True)
class MilestoneDate:
    """One labelled day or offset instant; roles may repeat and order matters."""

    role: str
    value: date | datetime

    def __post_init__(self) -> None:
        if not isinstance(self.role, str) or not self.role:
            raise ValueError("role must be a nonempty string")
        if isinstance(self.value, datetime):
            offset = self.value.utcoffset()
            if offset is None:
                raise ValueError("datetime must have an explicit UTC offset")
            if self.value.microsecond or offset % timedelta(minutes=1):
                raise ValueError("datetime must use whole seconds and a minute offset")
        elif not isinstance(self.value, date):
            raise TypeError("value must be a date or timezone-aware datetime")

    def _generated(self) -> MilestoneDateValue:
        if isinstance(self.value, datetime):
            return MilestoneDateValue(
                role=self.role, datetime_=self.value.isoformat(timespec="seconds")
            )
        return MilestoneDateValue(role=self.role, date=self.value.isoformat())

    @classmethod
    def _from(cls, row: MilestoneDateValue) -> Self:
        has_date = not isinstance(row.date, Unset)
        has_datetime = not isinstance(row.datetime_, Unset)
        if has_date == has_datetime:
            raise ProtocolError("Milestone date must have exactly one value")
        if has_date:
            try:
                value = date.fromisoformat(row.date)
            except (TypeError, ValueError):
                raise ProtocolError("Invalid milestone date") from None
        else:
            try:
                value = datetime.fromisoformat(row.datetime_)
            except (TypeError, ValueError):
                raise ProtocolError("Invalid milestone datetime") from None
        try:
            return cls(role=row.role, value=value)
        except (TypeError, ValueError):
            raise ProtocolError("Invalid milestone date") from None


def _dates(
    values: list[MilestoneDate] | tuple[MilestoneDate, ...],
) -> list[MilestoneDateValue]:
    if not isinstance(values, (list, tuple)) or any(
        not isinstance(value, MilestoneDate) for value in values
    ):
        raise TypeError("dates must be a list or tuple of MilestoneDate values")
    return [value._generated() for value in values]


@dataclass(frozen=True)
class MilestonePerson:
    """An explicit role for one person in the card's project."""

    identity_id: str
    role: Literal["participant", "responsible", "promised_to"]

    def __post_init__(self) -> None:
        if not isinstance(self.identity_id, str) or not self.identity_id:
            raise ValueError("identity_id must be a nonempty string")
        MilestonePersonRole(self.role)


def _people(
    values: list[MilestonePerson] | tuple[MilestonePerson, ...] | Unset,
) -> list[MilestonePersonValue] | Unset:
    if isinstance(values, Unset):
        return UNSET
    if not isinstance(values, (list, tuple)) or any(
        not isinstance(value, MilestonePerson) for value in values
    ):
        raise TypeError("people must be a list or tuple of MilestonePerson values")
    return [
        MilestonePersonValue(
            identity_id=value.identity_id, role=MilestonePersonRole(value.role)
        )
        for value in values
    ]


type MilestoneOutcome = Literal["outstanding", "completed", "cancelled", "skipped"]


def _resolution(outcome: MilestoneOutcome | Unset) -> MilestoneResolution | Unset:
    if isinstance(outcome, Unset):
        return UNSET
    return MilestoneResolution(outcome=MilestoneResolutionOutcome(outcome))


def _optional_text(name: str, value: str | None | Unset) -> None:
    if not isinstance(value, (str, type(None), Unset)):
        raise TypeError(f"{name} must be a string or None")


class CardMilestoneCollection(Collection["Milestone"]):
    """All milestones on one live card, including undated ones."""

    def __init__(self, card: Card) -> None:
        self._card = card
        super().__init__(card._project._holder)

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(self._card)

    @override
    def _fetch_page(self) -> tuple[list[Milestone], None]:
        rows = read_card_milestones(
            self._holder._call, self._card.project_id, self._card.id
        )
        return [
            Milestone._from(self._card._project, self, row, card_id=self._card.id)
            for row in rows
        ], None

    def get(self, milestone_id: str) -> Milestone:
        """Fetch by stable ID independently of this collection's cache."""
        identity = _identity(milestone_id)
        for milestone in self.all():
            if milestone.id == identity:
                return milestone
        raise NotFoundError(404, "not_found", "Milestone not found on this card")

    def create(
        self,
        *,
        dates: list[MilestoneDate] | tuple[MilestoneDate, ...] = (),
        people: list[MilestonePerson] | tuple[MilestonePerson, ...] | Unset = UNSET,
        outcome: MilestoneOutcome | Unset = UNSET,
        kind: str | None = None,
        description: str | None = None,
    ) -> Milestone:
        """Create a milestone; an empty dates sequence makes it undated."""
        encoded = _dates(dates)
        _optional_text("kind", kind)
        _optional_text("description", description)
        row = write_card_milestone_create(
            self._holder._call,
            self._card.project_id,
            self._card.id,
            MilestoneCreateBody(
                dates=encoded,
                kind=kind,
                description=description,
                people=_people(people),
                resolution=_resolution(outcome),
            ),
        )
        self.refresh()
        return Milestone._from(self._card._project, self, row, card_id=self._card.id)


def _bounds(
    start: date | datetime | None, end: date | datetime | None
) -> dict[str, Any]:
    values = [v for v in (start, end) if v is not None]
    if not values:
        return {}
    instants = isinstance(values[0], datetime)
    if any(
        not isinstance(v, date) or isinstance(v, datetime) != instants for v in values
    ):
        raise TypeError("start and end must both be dates or aware datetimes")
    params: dict[str, Any] = {}
    for name, value in (("first", start), ("last", end)):
        if isinstance(value, datetime):
            if value.utcoffset() is None:
                raise ValueError("datetime bounds must have explicit UTC offsets")
            if value.microsecond:
                raise ValueError("datetime bounds must use whole seconds")
            params[f"{name}_instant"] = int(value.timestamp())
        elif value is not None:
            params[f"{name}_day"] = value.isoformat()
    return params


class ProjectMilestones:
    """Search milestones by person or labelled date across one project."""

    def __init__(self, project: Project) -> None:
        self._project = project

    def between(
        self, start: date | datetime, end: date | datetime, *, role: str | None = None
    ) -> ProjectMilestoneResults:
        """Find milestones with a date in an inclusive range, of the role if given.

        Calendar days and offset instants are separate searches. A range whose
        start is after its end is empty. Results are lazy, cached until
        refresh(), and omit milestones on trashed cards.
        """
        if role is not None and (not isinstance(role, str) or not role):
            raise ValueError("role must be a nonempty string or None")
        if start is None or end is None:
            raise TypeError("start and end must both be dates or aware datetimes")
        params = _bounds(start, end)
        route = (
            milestones_by_instant_route
            if "first_instant" in params
            else milestones_by_day_route
        )
        return ProjectMilestoneResults(
            self._project, route, {**params, "role": UNSET if role is None else role}
        )

    def for_person(
        self,
        identity_id: str,
        *,
        role: Literal["any", "participant", "responsible", "promised_to"] = "any",
        counterpart_id: str | None = None,
        outcome: MilestoneOutcome | Literal["any"] = "any",
        kind: str | None = None,
        date_role: str | None = None,
        start: date | datetime | None = None,
        end: date | datetime | None = None,
    ) -> ProjectMilestoneResults:
        """Find a person's milestones, including undated promises unless filtering dates.

        The counterpart must hold the opposite promise role or also be a participant.
        Bounds are inclusive, may be open at either end, and order by newest matching
        date first. Without bounds, newest creations come first.

        Bounds given as dates leave out milestones dated with a time, and bounds given
        as datetimes leave out those with only a day. To find the latest of all, do both.
        """
        if not isinstance(identity_id, str) or not identity_id:
            raise ValueError("identity_id must be a nonempty string")
        if counterpart_id is not None and role == "any":
            raise ValueError("counterpart_id requires a specific role")
        params = _bounds(start, end)
        params.update(
            identity_id=identity_id, role=QueryRole(role), outcome=QueryOutcome(outcome)
        )
        for name, value in (
            ("counterpart_id", counterpart_id),
            ("kind", kind),
            ("date_role", date_role),
        ):
            if value is not None:
                if not isinstance(value, str) or not value:
                    raise ValueError(f"{name} must be a nonempty string or None")
                params[name] = value
        return ProjectMilestoneResults(self._project, identity_milestones_route, params)


class ProjectMilestoneResults(Collection["Milestone"]):
    """A cached project query; each result is the ordinary Milestone type."""

    def __init__(self, project: Project, route: Any, params: dict[str, Any]) -> None:
        self._project = project
        self._route = route
        self._params = params
        super().__init__(project._holder)

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(self._project, self._route, self._params)

    @override
    def _fetch_page(self) -> tuple[list[Milestone], str | None]:
        if self._route is identity_milestones_route:
            page = self._holder._call(
                self._route,
                self._project.id,
                **self._params,
                cursor=self._next or UNSET,
            )
            rows, cursor = page.items, page.next_cursor
        else:
            rows = self._holder._call(self._route, self._project.id, **self._params)
            cursor = None
        return [Milestone._from(self._project, self, row) for row in rows], cursor


def _identity(value: str) -> str:
    if not isinstance(value, str) or not value:
        raise ValueError("milestone_id must be a nonempty string")
    return value


@dataclass(frozen=True, eq=False)
class Milestone:
    """A card milestone; no completion state is inferred from its date roles."""

    id: str
    project_id: str
    card_id: str
    dates: tuple[MilestoneDate, ...]
    people: tuple[MilestonePerson, ...]
    outcome: MilestoneOutcome
    kind: str | None
    description: str | None
    created_at: int
    updated_at: int
    _project: Project = field(repr=False, compare=False)
    _listing: Collection[Milestone] = field(repr=False, compare=False)

    @cached_property
    def card(self) -> Card:
        """Fetch and cache the live card only when requested."""
        return self._project.cards.get(self.card_id)

    @classmethod
    def _from(
        cls,
        project: Project,
        listing: Collection[Milestone],
        row: Any,
        *,
        card_id: str | None = None,
    ) -> Self:
        if (
            not isinstance(row.card_id, str)
            or not row.card_id
            or (card_id is not None and row.card_id != card_id)
            or row.project_id != project.id
        ):
            raise ProtocolError("Milestone belongs to another card")
        if not isinstance(row.milestone_id, str) or not row.milestone_id:
            raise ProtocolError("Invalid milestone ID")
        return cls(
            id=row.milestone_id,
            project_id=row.project_id,
            card_id=row.card_id,
            dates=tuple(MilestoneDate._from(value) for value in row.dates),
            people=tuple(
                MilestonePerson(person.identity_id, person.role.value)
                for person in row.people
            ),
            outcome=row.resolution.outcome.value,
            kind=row.kind,
            description=row.description,
            created_at=row.created_at,
            updated_at=row.updated_at,
            _project=project,
            _listing=listing,
        )

    def _replace(self, fresh: Milestone) -> None:
        for member in fields(self):
            if member.name not in ("_project", "_listing"):
                object.__setattr__(self, member.name, getattr(fresh, member.name))

    def refresh(self) -> Self:
        self._replace(self._project.cards.get(self.card_id).milestones.get(self.id))
        return self

    def update(
        self,
        *,
        dates: list[MilestoneDate] | tuple[MilestoneDate, ...] | Unset = UNSET,
        people: list[MilestonePerson] | tuple[MilestonePerson, ...] | Unset = UNSET,
        outcome: MilestoneOutcome | Unset = UNSET,
        kind: str | None | Unset = UNSET,
        description: str | None | Unset = UNSET,
    ) -> Self:
        """Replace supplied fields. Use outcome="outstanding" to reopen without editing dates."""
        if all(
            isinstance(value, Unset)
            for value in (dates, people, outcome, kind, description)
        ):
            raise TypeError("Supply dates, people, outcome, kind, or description")
        encoded = UNSET if isinstance(dates, Unset) else _dates(dates)
        _optional_text("kind", kind)
        _optional_text("description", description)
        row = write_card_milestone_update(
            self._project._holder._call,
            self.project_id,
            self.card_id,
            self.id,
            MilestoneUpdateBody(
                dates=encoded,
                kind=kind,
                description=description,
                people=_people(people),
                resolution=_resolution(outcome),
            ),
        )
        self._listing.refresh()
        self._replace(
            Milestone._from(self._project, self._listing, row, card_id=self.card_id)
        )
        return self

    def remove(self) -> None:
        """Remove this milestone; removing one already gone changes nothing."""
        remaining = write_card_milestone_delete(
            self._project._holder._call, self.project_id, self.card_id, self.id
        )
        if any(row.milestone_id == self.id for row in remaining):
            raise ProtocolError("Milestone removal left the milestone in place")
        self._listing.refresh()
