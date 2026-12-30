from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.milestone_date import MilestoneDate
    from ..models.milestone_person import MilestonePerson
    from ..models.milestone_resolution import MilestoneResolution


T = TypeVar("T", bound="MilestoneUpdate")


@_attrs_define
class MilestoneUpdate:
    """A change to a milestone. Each field left out keeps its value.

    Attributes:
        dates (list[MilestoneDate] | Unset): The milestone's new dates, replacing all of them; empty for none.
        kind (None | str | Unset): What kind of milestone it is; null for none.
        description (None | str | Unset): A note on the milestone; null for none.
        people (list[MilestonePerson] | Unset): Replace the people and roles. An empty list clears them. Omit to keep
            them.
        resolution (MilestoneResolution | Unset): The current outcome recorded by the user. It neither requires nor
            supplies a date.
    """

    dates: list[MilestoneDate] | Unset = UNSET
    kind: None | str | Unset = UNSET
    description: None | str | Unset = UNSET
    people: list[MilestonePerson] | Unset = UNSET
    resolution: MilestoneResolution | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        dates: list[dict[str, Any]] | Unset = UNSET
        if not isinstance(self.dates, Unset):
            dates = []
            for dates_item_data in self.dates:
                dates_item = dates_item_data.to_dict()
                dates.append(dates_item)

        kind: None | str | Unset
        if isinstance(self.kind, Unset):
            kind = UNSET
        else:
            kind = self.kind

        description: None | str | Unset
        if isinstance(self.description, Unset):
            description = UNSET
        else:
            description = self.description

        people: list[dict[str, Any]] | Unset = UNSET
        if not isinstance(self.people, Unset):
            people = []
            for people_item_data in self.people:
                people_item = people_item_data.to_dict()
                people.append(people_item)

        resolution: dict[str, Any] | Unset = UNSET
        if not isinstance(self.resolution, Unset):
            resolution = self.resolution.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update({})
        if dates is not UNSET:
            field_dict["dates"] = dates
        if kind is not UNSET:
            field_dict["kind"] = kind
        if description is not UNSET:
            field_dict["description"] = description
        if people is not UNSET:
            field_dict["people"] = people
        if resolution is not UNSET:
            field_dict["resolution"] = resolution

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.milestone_date import MilestoneDate
        from ..models.milestone_person import MilestonePerson
        from ..models.milestone_resolution import MilestoneResolution

        d = dict(src_dict)
        _dates = d.pop("dates", UNSET)
        dates: list[MilestoneDate] | Unset = UNSET
        if _dates is not UNSET:
            dates = []
            for dates_item_data in _dates:
                dates_item = MilestoneDate.from_dict(dates_item_data)

                dates.append(dates_item)

        def _parse_kind(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        kind = _parse_kind(d.pop("kind", UNSET))

        def _parse_description(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        description = _parse_description(d.pop("description", UNSET))

        _people = d.pop("people", UNSET)
        people: list[MilestonePerson] | Unset = UNSET
        if _people is not UNSET:
            people = []
            for people_item_data in _people:
                people_item = MilestonePerson.from_dict(people_item_data)

                people.append(people_item)

        _resolution = d.pop("resolution", UNSET)
        resolution: MilestoneResolution | Unset
        if isinstance(_resolution, Unset):
            resolution = UNSET
        else:
            resolution = MilestoneResolution.from_dict(_resolution)

        milestone_update = cls(
            dates=dates,
            kind=kind,
            description=description,
            people=people,
            resolution=resolution,
        )

        return milestone_update
