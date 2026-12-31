from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_author_resolution_reason import GitAuthorResolutionReason
from ..models.git_author_resolution_state import GitAuthorResolutionState

T = TypeVar("T", bound="GitAuthorResolution")


@_attrs_define
class GitAuthorResolution:
    """Which project person, if any, the evidence identifies at the given author time.

    Attributes:
        state (GitAuthorResolutionState): Resolved only for exactly one distinct Identity with applicable claims.
        identity_id (None | str): That Identity's ID, or null for ambiguous and unknown authors.
        reason (GitAuthorResolutionReason): Why this author was resolved or left unresolved.
        claim_ids (list[str]): All applicable claims in ID order. Open each with get_claim to inspect its subject,
            source and dates.
    """

    state: GitAuthorResolutionState
    identity_id: None | str
    reason: GitAuthorResolutionReason
    claim_ids: list[str]

    def to_dict(self) -> dict[str, Any]:
        state = self.state.value

        identity_id: None | str
        identity_id = self.identity_id

        reason = self.reason.value

        claim_ids = self.claim_ids

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "state": state,
                "identity_id": identity_id,
                "reason": reason,
                "claim_ids": claim_ids,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        state = GitAuthorResolutionState(d.pop("state"))

        def _parse_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        identity_id = _parse_identity_id(d.pop("identity_id"))

        reason = GitAuthorResolutionReason(d.pop("reason"))

        claim_ids = cast(list[str], d.pop("claim_ids"))

        git_author_resolution = cls(
            state=state,
            identity_id=identity_id,
            reason=reason,
            claim_ids=claim_ids,
        )

        return git_author_resolution
