from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.briefing_card import BriefingCard
    from ..models.briefing_resource import BriefingResource
    from ..models.milestone import Milestone


T = TypeVar("T", bound="IdentityBriefing")


@_attrs_define
class IdentityBriefing:
    """Evidence about a person, with independent limits for each section.

    Attributes:
        project_id (str):
        identity_id (str):
        viewer_id (None | str): The explicitly requested other person, or null for any counterpart.
        recent_cards (list[BriefingCard]): Live links by card update descending, then card ID and link kind.
        recent_resources (list[BriefingResource]): Resource claims by Resource update descending, then Resource ID and
            claim ID.
        recorded_days (list[Milestone]): Meetings with an occurred day, latest matching day first.
        recorded_instants (list[Milestone]): Meetings with an occurred instant, latest matching instant first.
        unconfirmed_days (list[Milestone]): Outstanding meetings with a start day before the as_of day, latest matching
            day first.
        unconfirmed_instants (list[Milestone]): Outstanding meetings with a start instant before as_of, latest matching
            instant first.
        upcoming_days (list[Milestone]): Outstanding meetings with a start day, earliest matching day first.
        upcoming_instants (list[Milestone]): Outstanding meetings with a start instant, earliest matching instant first.
        responsible (list[Milestone]): Open work this person owes, newest creation first. The viewer, if supplied, is
            promised_to.
        promised_to (list[Milestone]): Open work promised to this person, newest creation first. The viewer, if
            supplied, is responsible.
        more (list[str]): Names of sections with omitted results. Increase limit or use the underlying reads to explore
            further.
    """

    project_id: str
    identity_id: str
    viewer_id: None | str
    recent_cards: list[BriefingCard]
    recent_resources: list[BriefingResource]
    recorded_days: list[Milestone]
    recorded_instants: list[Milestone]
    unconfirmed_days: list[Milestone]
    unconfirmed_instants: list[Milestone]
    upcoming_days: list[Milestone]
    upcoming_instants: list[Milestone]
    responsible: list[Milestone]
    promised_to: list[Milestone]
    more: list[str]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        identity_id = self.identity_id

        viewer_id: None | str
        viewer_id = self.viewer_id

        recent_cards = []
        for recent_cards_item_data in self.recent_cards:
            recent_cards_item = recent_cards_item_data.to_dict()
            recent_cards.append(recent_cards_item)

        recent_resources = []
        for recent_resources_item_data in self.recent_resources:
            recent_resources_item = recent_resources_item_data.to_dict()
            recent_resources.append(recent_resources_item)

        recorded_days = []
        for recorded_days_item_data in self.recorded_days:
            recorded_days_item = recorded_days_item_data.to_dict()
            recorded_days.append(recorded_days_item)

        recorded_instants = []
        for recorded_instants_item_data in self.recorded_instants:
            recorded_instants_item = recorded_instants_item_data.to_dict()
            recorded_instants.append(recorded_instants_item)

        unconfirmed_days = []
        for unconfirmed_days_item_data in self.unconfirmed_days:
            unconfirmed_days_item = unconfirmed_days_item_data.to_dict()
            unconfirmed_days.append(unconfirmed_days_item)

        unconfirmed_instants = []
        for unconfirmed_instants_item_data in self.unconfirmed_instants:
            unconfirmed_instants_item = unconfirmed_instants_item_data.to_dict()
            unconfirmed_instants.append(unconfirmed_instants_item)

        upcoming_days = []
        for upcoming_days_item_data in self.upcoming_days:
            upcoming_days_item = upcoming_days_item_data.to_dict()
            upcoming_days.append(upcoming_days_item)

        upcoming_instants = []
        for upcoming_instants_item_data in self.upcoming_instants:
            upcoming_instants_item = upcoming_instants_item_data.to_dict()
            upcoming_instants.append(upcoming_instants_item)

        responsible = []
        for responsible_item_data in self.responsible:
            responsible_item = responsible_item_data.to_dict()
            responsible.append(responsible_item)

        promised_to = []
        for promised_to_item_data in self.promised_to:
            promised_to_item = promised_to_item_data.to_dict()
            promised_to.append(promised_to_item)

        more = self.more

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "identity_id": identity_id,
                "viewer_id": viewer_id,
                "recent_cards": recent_cards,
                "recent_resources": recent_resources,
                "recorded_days": recorded_days,
                "recorded_instants": recorded_instants,
                "unconfirmed_days": unconfirmed_days,
                "unconfirmed_instants": unconfirmed_instants,
                "upcoming_days": upcoming_days,
                "upcoming_instants": upcoming_instants,
                "responsible": responsible,
                "promised_to": promised_to,
                "more": more,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.briefing_card import BriefingCard
        from ..models.briefing_resource import BriefingResource
        from ..models.milestone import Milestone

        d = dict(src_dict)
        project_id = d.pop("project_id")

        identity_id = d.pop("identity_id")

        def _parse_viewer_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        viewer_id = _parse_viewer_id(d.pop("viewer_id"))

        recent_cards = []
        _recent_cards = d.pop("recent_cards")
        for recent_cards_item_data in _recent_cards:
            recent_cards_item = BriefingCard.from_dict(recent_cards_item_data)

            recent_cards.append(recent_cards_item)

        recent_resources = []
        _recent_resources = d.pop("recent_resources")
        for recent_resources_item_data in _recent_resources:
            recent_resources_item = BriefingResource.from_dict(
                recent_resources_item_data
            )

            recent_resources.append(recent_resources_item)

        recorded_days = []
        _recorded_days = d.pop("recorded_days")
        for recorded_days_item_data in _recorded_days:
            recorded_days_item = Milestone.from_dict(recorded_days_item_data)

            recorded_days.append(recorded_days_item)

        recorded_instants = []
        _recorded_instants = d.pop("recorded_instants")
        for recorded_instants_item_data in _recorded_instants:
            recorded_instants_item = Milestone.from_dict(recorded_instants_item_data)

            recorded_instants.append(recorded_instants_item)

        unconfirmed_days = []
        _unconfirmed_days = d.pop("unconfirmed_days")
        for unconfirmed_days_item_data in _unconfirmed_days:
            unconfirmed_days_item = Milestone.from_dict(unconfirmed_days_item_data)

            unconfirmed_days.append(unconfirmed_days_item)

        unconfirmed_instants = []
        _unconfirmed_instants = d.pop("unconfirmed_instants")
        for unconfirmed_instants_item_data in _unconfirmed_instants:
            unconfirmed_instants_item = Milestone.from_dict(
                unconfirmed_instants_item_data
            )

            unconfirmed_instants.append(unconfirmed_instants_item)

        upcoming_days = []
        _upcoming_days = d.pop("upcoming_days")
        for upcoming_days_item_data in _upcoming_days:
            upcoming_days_item = Milestone.from_dict(upcoming_days_item_data)

            upcoming_days.append(upcoming_days_item)

        upcoming_instants = []
        _upcoming_instants = d.pop("upcoming_instants")
        for upcoming_instants_item_data in _upcoming_instants:
            upcoming_instants_item = Milestone.from_dict(upcoming_instants_item_data)

            upcoming_instants.append(upcoming_instants_item)

        responsible = []
        _responsible = d.pop("responsible")
        for responsible_item_data in _responsible:
            responsible_item = Milestone.from_dict(responsible_item_data)

            responsible.append(responsible_item)

        promised_to = []
        _promised_to = d.pop("promised_to")
        for promised_to_item_data in _promised_to:
            promised_to_item = Milestone.from_dict(promised_to_item_data)

            promised_to.append(promised_to_item)

        more = cast(list[str], d.pop("more"))

        identity_briefing = cls(
            project_id=project_id,
            identity_id=identity_id,
            viewer_id=viewer_id,
            recent_cards=recent_cards,
            recent_resources=recent_resources,
            recorded_days=recorded_days,
            recorded_instants=recorded_instants,
            unconfirmed_days=unconfirmed_days,
            unconfirmed_instants=unconfirmed_instants,
            upcoming_days=upcoming_days,
            upcoming_instants=upcoming_instants,
            responsible=responsible,
            promised_to=promised_to,
            more=more,
        )

        return identity_briefing
