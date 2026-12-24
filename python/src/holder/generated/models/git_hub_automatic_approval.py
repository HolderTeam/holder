from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubAutomaticApproval")


@_attrs_define
class GitHubAutomaticApproval:
    """Whether this device adds devices to a project's repository without asking.

    Attributes:
        enabled (bool): Whether it does. Requests that were edited, or whose key was added by hand, still wait for the
            owner.
    """

    enabled: bool

    def to_dict(self) -> dict[str, Any]:
        enabled = self.enabled

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "enabled": enabled,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        enabled = d.pop("enabled")

        git_hub_automatic_approval = cls(
            enabled=enabled,
        )

        return git_hub_automatic_approval
