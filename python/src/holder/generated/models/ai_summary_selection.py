from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiSummarySelection")


@_attrs_define
class AiSummarySelection:
    """Choose source notes and one fixed parent in this project. No model call.

    Attributes:
        project_id (str): Project containing the selected notes.
        card_ids (list[str]): One to eight different live plain cards, in processing order.
        parent_id (str): Exact ID of a different live plain note in the same project.
        runner_id (str): The built-in local runner or an explicitly selected cloud account type and provider.
        model (str): Exact model, or empty to resolve one during preview.
    """

    project_id: str
    card_ids: list[str]
    parent_id: str
    runner_id: str
    model: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        card_ids = self.card_ids

        parent_id = self.parent_id

        runner_id = self.runner_id

        model = self.model

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "card_ids": card_ids,
                "parent_id": parent_id,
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

        parent_id = d.pop("parent_id")

        runner_id = d.pop("runner_id")

        model = d.pop("model")

        ai_summary_selection = cls(
            project_id=project_id,
            card_ids=card_ids,
            parent_id=parent_id,
            runner_id=runner_id,
            model=model,
        )

        return ai_summary_selection
