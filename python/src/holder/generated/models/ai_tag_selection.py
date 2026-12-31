from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiTagSelection")


@_attrs_define
class AiTagSelection:
    """Select saved notes and existing project tags for a preview. No model call.

    Attributes:
        project_id (str): Project containing the selected notes.
        card_ids (list[str]): One to sixteen different live plain cards, in processing order.
        tags (list[str]): One to eight existing normalized tag names.
        runner_id (str): The built-in local runner or an explicitly selected cloud account type and provider.
        model (str): Exact model, or empty to resolve one during preview.
    """

    project_id: str
    card_ids: list[str]
    tags: list[str]
    runner_id: str
    model: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        card_ids = self.card_ids

        tags = self.tags

        runner_id = self.runner_id

        model = self.model

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "card_ids": card_ids,
                "tags": tags,
                "runner_id": runner_id,
                "model": model,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        card_ids = cast(list[str], d.pop("card_ids"))

        tags = cast(list[str], d.pop("tags"))

        runner_id = d.pop("runner_id")

        model = d.pop("model")

        ai_tag_selection = cls(
            project_id=project_id,
            card_ids=card_ids,
            tags=tags,
            runner_id=runner_id,
            model=model,
        )

        return ai_tag_selection
