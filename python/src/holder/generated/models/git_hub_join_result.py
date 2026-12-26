from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_join_outcome import GitHubJoinOutcome

T = TypeVar("T", bound="GitHubJoinResult")


@_attrs_define
class GitHubJoinResult:
    """What joining a project shared with the signed-in account did.

    Attributes:
        outcome (GitHubJoinOutcome):
    """

    outcome: GitHubJoinOutcome

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        outcome = GitHubJoinOutcome(d.pop("outcome"))

        git_hub_join_result = cls(
            outcome=outcome,
        )

        return git_hub_join_result
