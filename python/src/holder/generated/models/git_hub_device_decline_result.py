from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_decline_outcome import GitHubDeclineOutcome

T = TypeVar("T", bound="GitHubDeviceDeclineResult")


@_attrs_define
class GitHubDeviceDeclineResult:
    """What declining a request did.

    Attributes:
        outcome (GitHubDeclineOutcome):
    """

    outcome: GitHubDeclineOutcome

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
        outcome = GitHubDeclineOutcome(d.pop("outcome"))

        git_hub_device_decline_result = cls(
            outcome=outcome,
        )

        return git_hub_device_decline_result
