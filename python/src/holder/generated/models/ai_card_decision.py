from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_card_decision_action import AiCardDecisionAction

if TYPE_CHECKING:
    from ..models.ai_card_draft import AiCardDraft


T = TypeVar("T", bound="AiCardDecision")


@_attrs_define
class AiCardDecision:
    """A local decision on a completed draft run. Only a person reviewing the drafts can submit it.

    Attributes:
        project_id (str): Current project, which must still own the run and thread.
        thread_id (str): The conversation being reviewed.
        action (AiCardDecisionAction): Create the selected drafts or move unchanged cards from the same creation to
            Trash.
        cards (list[AiCardDraft]): One to eight selected drafts in review order. Repeat this exact selection for retries
            and undo.
    """

    project_id: str
    thread_id: str
    action: AiCardDecisionAction
    cards: list[AiCardDraft]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        thread_id = self.thread_id

        action = self.action.value

        cards = []
        for cards_item_data in self.cards:
            cards_item = cards_item_data.to_dict()
            cards.append(cards_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "thread_id": thread_id,
                "action": action,
                "cards": cards,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_card_draft import AiCardDraft

        d = dict(src_dict)
        project_id = d.pop("project_id")

        thread_id = d.pop("thread_id")

        action = AiCardDecisionAction(d.pop("action"))

        cards = []
        _cards = d.pop("cards")
        for cards_item_data in _cards:
            cards_item = AiCardDraft.from_dict(cards_item_data)

            cards.append(cards_item)

        ai_card_decision = cls(
            project_id=project_id,
            thread_id=thread_id,
            action=action,
            cards=cards,
        )

        return ai_card_decision
