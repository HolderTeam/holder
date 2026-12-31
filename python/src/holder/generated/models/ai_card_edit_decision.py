from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_card_edit_decision_action import AiCardEditDecisionAction
from ..types import UNSET, Unset

T = TypeVar("T", bound="AiCardEditDecision")


@_attrs_define
class AiCardEditDecision:
    """A local review of a replacement body for the exact card shown to the assistant.

    Attributes:
        project_id (str): The current project, which must own the thread, run and card.
        thread_id (str): The conversation containing the proposal.
        action (AiCardEditDecisionAction): Apply the reviewed text or undo this run's edit if the saved revision is
            still current.
        card_id (str): Stable ID of the live card. Titles are never resolved.
        source_revision (str): The revision the assistant saw, even after refreshing a stale comparison.
        base_revision (str): The revision used for the most recently reviewed comparison.
        before (str): The complete original body at base_revision. Repeat on retry and undo.
        after (str): The complete reviewed replacement body. Repeat on retry and undo.
        edited_by_user (bool | Unset): The reviewer changed the suggested replacement before saving. Default: False.
    """

    project_id: str
    thread_id: str
    action: AiCardEditDecisionAction
    card_id: str
    source_revision: str
    base_revision: str
    before: str
    after: str
    edited_by_user: bool | Unset = False

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        thread_id = self.thread_id

        action = self.action.value

        card_id = self.card_id

        source_revision = self.source_revision

        base_revision = self.base_revision

        before = self.before

        after = self.after

        edited_by_user = self.edited_by_user

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "thread_id": thread_id,
                "action": action,
                "card_id": card_id,
                "source_revision": source_revision,
                "base_revision": base_revision,
                "before": before,
                "after": after,
            }
        )
        if edited_by_user is not UNSET:
            field_dict["edited_by_user"] = edited_by_user

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        thread_id = d.pop("thread_id")

        action = AiCardEditDecisionAction(d.pop("action"))

        card_id = d.pop("card_id")

        source_revision = d.pop("source_revision")

        base_revision = d.pop("base_revision")

        before = d.pop("before")

        after = d.pop("after")

        edited_by_user = d.pop("edited_by_user", UNSET)

        ai_card_edit_decision = cls(
            project_id=project_id,
            thread_id=thread_id,
            action=action,
            card_id=card_id,
            source_revision=source_revision,
            base_revision=base_revision,
            before=before,
            after=after,
            edited_by_user=edited_by_user,
        )

        return ai_card_edit_decision
