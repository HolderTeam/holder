from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_connection_decision_action import AiConnectionDecisionAction

if TYPE_CHECKING:
    from ..models.ai_connection_addition import AiConnectionAddition


T = TypeVar("T", bound="AiConnectionDecision")


@_attrs_define
class AiConnectionDecision:
    """Apply or undo a reviewed subset of the suggestions for one saved card.

    Attributes:
        project_id (str): The project that owns every card, the conversation and the run.
        thread_id (str): The thread containing the completed reply.
        action (AiConnectionDecisionAction): Apply once or undo only confirmed additions from this batch.
        card_id (str): The stable ID of the source card.
        source_revision (str): The revision used for the suggestion run.
        base_revision (str): The latest explicitly reviewed source revision.
        additions (list[AiConnectionAddition]): One to eight selected additions in review order. Repeat exactly on retry
            and undo.
    """

    project_id: str
    thread_id: str
    action: AiConnectionDecisionAction
    card_id: str
    source_revision: str
    base_revision: str
    additions: list[AiConnectionAddition]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        thread_id = self.thread_id

        action = self.action.value

        card_id = self.card_id

        source_revision = self.source_revision

        base_revision = self.base_revision

        additions = []
        for additions_item_data in self.additions:
            additions_item = additions_item_data.to_dict()
            additions.append(additions_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "thread_id": thread_id,
                "action": action,
                "card_id": card_id,
                "source_revision": source_revision,
                "base_revision": base_revision,
                "additions": additions,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_connection_addition import (
            AiConnectionAddition,
        )

        d = dict(src_dict)
        project_id = d.pop("project_id")

        thread_id = d.pop("thread_id")

        action = AiConnectionDecisionAction(d.pop("action"))

        card_id = d.pop("card_id")

        source_revision = d.pop("source_revision")

        base_revision = d.pop("base_revision")

        additions = []
        _additions = d.pop("additions")
        for additions_item_data in _additions:
            additions_item = AiConnectionAddition.from_dict(additions_item_data)

            additions.append(additions_item)

        ai_connection_decision = cls(
            project_id=project_id,
            thread_id=thread_id,
            action=action,
            card_id=card_id,
            source_revision=source_revision,
            base_revision=base_revision,
            additions=additions,
        )

        return ai_connection_decision
