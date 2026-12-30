from __future__ import annotations

from collections.abc import Mapping
from typing import (
    TYPE_CHECKING,
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_plan_change import AiPlanChange


T = TypeVar("T", bound="AiPlanDecision")


@_attrs_define
class AiPlanDecision:
    """The exact ordered selection reviewed in Holder, frozen across retries.

    Attributes:
        project_id (str): Project containing every card and the run.
        thread_id (str): Conversation containing the completed plan.
        action (Literal['apply']): Apply the reviewed changes once.
        card_id (str): Full ID of the saved source used in this run.
        source_revision (str): Revision shown to the assistant.
        before (str): Original saved body for a selected edit, empty otherwise.
        changes (list[AiPlanChange]): One to sixteen changes. Creations first, then an optional edit, then tags and
            links.
    """

    project_id: str
    thread_id: str
    action: Literal["apply"]
    card_id: str
    source_revision: str
    before: str
    changes: list[AiPlanChange]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        thread_id = self.thread_id

        action = self.action

        card_id = self.card_id

        source_revision = self.source_revision

        before = self.before

        changes = []
        for changes_item_data in self.changes:
            changes_item = changes_item_data.to_dict()
            changes.append(changes_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "thread_id": thread_id,
                "action": action,
                "card_id": card_id,
                "source_revision": source_revision,
                "before": before,
                "changes": changes,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_plan_change import AiPlanChange

        d = dict(src_dict)
        project_id = d.pop("project_id")

        thread_id = d.pop("thread_id")

        action = cast(Literal["apply"], d.pop("action"))
        if action != "apply":
            raise ValueError(f"action must match const 'apply', got '{action}'")

        card_id = d.pop("card_id")

        source_revision = d.pop("source_revision")

        before = d.pop("before")

        changes = []
        _changes = d.pop("changes")
        for changes_item_data in _changes:
            changes_item = AiPlanChange.from_dict(changes_item_data)

            changes.append(changes_item)

        ai_plan_decision = cls(
            project_id=project_id,
            thread_id=thread_id,
            action=action,
            card_id=card_id,
            source_revision=source_revision,
            before=before,
            changes=changes,
        )

        return ai_plan_decision
