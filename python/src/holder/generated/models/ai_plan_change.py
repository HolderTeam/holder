from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_plan_change_kind import AiPlanChangeKind
from ..types import UNSET, Unset

T = TypeVar("T", bound="AiPlanChange")


@_attrs_define
class AiPlanChange:
    """One reviewed change. New cards use batch-local letters A through H.

    Attributes:
        kind (AiPlanChangeKind): Create a draft, replace the source body, add a tag or add a directed link.
        source (str): The word source for the original card, or a letter declared by one selected creation.
        title (str): The new card title for creation, empty otherwise.
        value (str): The proposed body, tag name, or link destination (source, a letter or existing).
        target_id (str): Full ID for an existing destination outside the plan. Empty otherwise.
        target_revision (str): Reviewed revision of that destination. Empty otherwise.
        edited_by_user (bool | Unset): The reviewer changed the proposed title or body before saving. Default: False.
    """

    kind: AiPlanChangeKind
    source: str
    title: str
    value: str
    target_id: str
    target_revision: str
    edited_by_user: bool | Unset = False

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind.value

        source = self.source

        title = self.title

        value = self.value

        target_id = self.target_id

        target_revision = self.target_revision

        edited_by_user = self.edited_by_user

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "source": source,
                "title": title,
                "value": value,
                "target_id": target_id,
                "target_revision": target_revision,
            }
        )
        if edited_by_user is not UNSET:
            field_dict["edited_by_user"] = edited_by_user

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = AiPlanChangeKind(d.pop("kind"))

        source = d.pop("source")

        title = d.pop("title")

        value = d.pop("value")

        target_id = d.pop("target_id")

        target_revision = d.pop("target_revision")

        edited_by_user = d.pop("edited_by_user", UNSET)

        ai_plan_change = cls(
            kind=kind,
            source=source,
            title=title,
            value=value,
            target_id=target_id,
            target_revision=target_revision,
            edited_by_user=edited_by_user,
        )

        return ai_plan_change
