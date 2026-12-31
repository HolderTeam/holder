from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiTagPermission")


@_attrs_define
class AiTagPermission:
    """One temporary permission. The daemon fixes the selection and all limits before launch.

    Attributes:
        assignment_id (str): The local assignment, also used to inspect or undo confirmed saves.
        project_id (str): Fixed project ID.
        project_name (str): Project name at preview.
        card_ids (list[str]): Selected saved notes, in order.
        tags (list[str]): Permitted existing tags. At most one addition per note.
        runner_id (str): Selected provider or local runner.
        model (str): Exact model for this assignment.
        account (str): Local profile or cloud account label. No credentials.
        expires_at (int): Deadline in epoch seconds, including any pauses.
        max_calls (int): Maximum model invocations.
        max_changes (int): Maximum tag additions.
        calls (int): Invocations reserved so far, including failures.
        changed (int): Confirmed saves.
        processed (int): Number of cards with a final outcome.
        status (str): Preview, running, locked, or a terminal outcome. See History for individual cards.
        confirmation (str): Single-use confirmation returned only for preview or a resumable lock.
        too_long_card_ids (list[str]): Selected notes over 4,096 UTF-8 bytes for title and body together, in selection
            order.
            They are skipped without a model call and excluded from both limits.
    """

    assignment_id: str
    project_id: str
    project_name: str
    card_ids: list[str]
    tags: list[str]
    runner_id: str
    model: str
    account: str
    expires_at: int
    max_calls: int
    max_changes: int
    calls: int
    changed: int
    processed: int
    status: str
    confirmation: str
    too_long_card_ids: list[str]

    def to_dict(self) -> dict[str, Any]:
        assignment_id = self.assignment_id

        project_id = self.project_id

        project_name = self.project_name

        card_ids = self.card_ids

        tags = self.tags

        runner_id = self.runner_id

        model = self.model

        account = self.account

        expires_at = self.expires_at

        max_calls = self.max_calls

        max_changes = self.max_changes

        calls = self.calls

        changed = self.changed

        processed = self.processed

        status = self.status

        confirmation = self.confirmation

        too_long_card_ids = self.too_long_card_ids

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "assignment_id": assignment_id,
                "project_id": project_id,
                "project_name": project_name,
                "card_ids": card_ids,
                "tags": tags,
                "runner_id": runner_id,
                "model": model,
                "account": account,
                "expires_at": expires_at,
                "max_calls": max_calls,
                "max_changes": max_changes,
                "calls": calls,
                "changed": changed,
                "processed": processed,
                "status": status,
                "confirmation": confirmation,
                "too_long_card_ids": too_long_card_ids,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        assignment_id = d.pop("assignment_id")

        project_id = d.pop("project_id")

        project_name = d.pop("project_name")

        card_ids = cast(list[str], d.pop("card_ids"))

        tags = cast(list[str], d.pop("tags"))

        runner_id = d.pop("runner_id")

        model = d.pop("model")

        account = d.pop("account")

        expires_at = d.pop("expires_at")

        max_calls = d.pop("max_calls")

        max_changes = d.pop("max_changes")

        calls = d.pop("calls")

        changed = d.pop("changed")

        processed = d.pop("processed")

        status = d.pop("status")

        confirmation = d.pop("confirmation")

        too_long_card_ids = cast(list[str], d.pop("too_long_card_ids"))

        ai_tag_permission = cls(
            assignment_id=assignment_id,
            project_id=project_id,
            project_name=project_name,
            card_ids=card_ids,
            tags=tags,
            runner_id=runner_id,
            model=model,
            account=account,
            expires_at=expires_at,
            max_calls=max_calls,
            max_changes=max_changes,
            calls=calls,
            changed=changed,
            processed=processed,
            status=status,
            confirmation=confirmation,
            too_long_card_ids=too_long_card_ids,
        )

        return ai_tag_permission
