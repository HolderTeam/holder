from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_device_outcome import GitHubDeviceOutcome

T = TypeVar("T", bound="GitHubDeviceRemoval")


@_attrs_define
class GitHubDeviceRemoval:
    """What became of a device whose access was to be removed.

    Attributes:
        deploy_key_id (int): Its key's ID on GitHub.
        outcome (GitHubDeviceOutcome):
    """

    deploy_key_id: int
    outcome: GitHubDeviceOutcome

    def to_dict(self) -> dict[str, Any]:
        deploy_key_id = self.deploy_key_id

        outcome = self.outcome.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "deploy_key_id": deploy_key_id,
                "outcome": outcome,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        deploy_key_id = d.pop("deploy_key_id")

        outcome = GitHubDeviceOutcome(d.pop("outcome"))

        git_hub_device_removal = cls(
            deploy_key_id=deploy_key_id,
            outcome=outcome,
        )

        return git_hub_device_removal
