from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_invitation_outcome import GitHubInvitationOutcome

T = TypeVar("T", bound="GitHubInvitationResult")


@_attrs_define
class GitHubInvitationResult:
    """What inviting someone did.

    Attributes:
        outcome (GitHubInvitationOutcome):
        invitation_id (int | None): The invitation waiting for them, for the project's file; null when there's none, or
            GitHub didn't say.
    """

    outcome: GitHubInvitationOutcome
    invitation_id: int | None

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        invitation_id: int | None
        invitation_id = self.invitation_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
                "invitation_id": invitation_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        outcome = GitHubInvitationOutcome(d.pop("outcome"))

        def _parse_invitation_id(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        invitation_id = _parse_invitation_id(d.pop("invitation_id"))

        git_hub_invitation_result = cls(
            outcome=outcome,
            invitation_id=invitation_id,
        )

        return git_hub_invitation_result
