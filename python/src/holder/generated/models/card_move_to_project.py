from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="CardMoveToProject")


@_attrs_define
class CardMoveToProject:
    """The project a card moves to, and where that project keeps the files attached to it.

    Attributes:
        project_id (str):
        location_id (str | Unset): The storage location, in that project, for the attached files. May be left out when
            it has only one, or when
            nothing is attached.
    """

    project_id: str
    location_id: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        location_id = self.location_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
            }
        )
        if location_id is not UNSET:
            field_dict["location_id"] = location_id

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        location_id = d.pop("location_id", UNSET)

        card_move_to_project = cls(
            project_id=project_id,
            location_id=location_id,
        )

        return card_move_to_project
