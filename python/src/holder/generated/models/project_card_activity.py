from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="ProjectCardActivity")


@_attrs_define
class ProjectCardActivity:
    """How much a project holds and when it last changed, for showing projects in a list.

    Attributes:
        project_id (str):
        card_count (int): The project's live cards, without AI cards and threads.
        last_card_change_at (int | Unset): When a card in the project last changed, moving one to the trash included;
            absent when it has no cards.
    """

    project_id: str
    card_count: int
    last_card_change_at: int | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        card_count = self.card_count

        last_card_change_at = self.last_card_change_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "card_count": card_count,
            }
        )
        if last_card_change_at is not UNSET:
            field_dict["last_card_change_at"] = last_card_change_at

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        card_count = d.pop("card_count")

        last_card_change_at = d.pop("last_card_change_at", UNSET)

        project_card_activity = cls(
            project_id=project_id,
            card_count=card_count,
            last_card_change_at=last_card_change_at,
        )

        return project_card_activity
