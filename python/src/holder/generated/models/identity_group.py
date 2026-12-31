from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.identity_match import IdentityMatch


T = TypeVar("T", bound="IdentityGroup")


@_attrs_define
class IdentityGroup:
    """The records connected by confirmed matches in one project snapshot.

    Attributes:
        project_id (str):
        identity_id (str):
        identity_ids (list[str]): The starting record and everyone reachable through confirmed pairs, once each in ID
            order.
        matches (list[IdentityMatch]): All pairs touching these records, including unresolved proposals, ordered by
            first and second ID.
    """

    project_id: str
    identity_id: str
    identity_ids: list[str]
    matches: list[IdentityMatch]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        identity_id = self.identity_id

        identity_ids = self.identity_ids

        matches = []
        for matches_item_data in self.matches:
            matches_item = matches_item_data.to_dict()
            matches.append(matches_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "identity_id": identity_id,
                "identity_ids": identity_ids,
                "matches": matches,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.identity_match import IdentityMatch

        d = dict(src_dict)
        project_id = d.pop("project_id")

        identity_id = d.pop("identity_id")

        identity_ids = cast(list[str], d.pop("identity_ids"))

        matches = []
        _matches = d.pop("matches")
        for matches_item_data in _matches:
            matches_item = IdentityMatch.from_dict(matches_item_data)

            matches.append(matches_item)

        identity_group = cls(
            project_id=project_id,
            identity_id=identity_id,
            identity_ids=identity_ids,
            matches=matches,
        )

        return identity_group
