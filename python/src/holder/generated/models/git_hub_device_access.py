from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_device_access_status import GitHubDeviceAccessStatus

T = TypeVar("T", bound="GitHubDeviceAccess")


@_attrs_define
class GitHubDeviceAccess:
    """This device's own request to join a project's repository.

    Attributes:
        status (GitHubDeviceAccessStatus):
        issue_number (int | None): Its issue on GitHub; null when it hasn't asked.
        key_fingerprint (None | str): The fingerprint of this device's key for the repository, for its owner to compare;
            null when it has none yet.
    """

    status: GitHubDeviceAccessStatus
    issue_number: int | None
    key_fingerprint: None | str

    def to_dict(self) -> dict[str, Any]:
        status = self.status.value

        issue_number: int | None
        issue_number = self.issue_number

        key_fingerprint: None | str
        key_fingerprint = self.key_fingerprint

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "status": status,
                "issue_number": issue_number,
                "key_fingerprint": key_fingerprint,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        status = GitHubDeviceAccessStatus(d.pop("status"))

        def _parse_issue_number(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        issue_number = _parse_issue_number(d.pop("issue_number"))

        def _parse_key_fingerprint(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        key_fingerprint = _parse_key_fingerprint(d.pop("key_fingerprint"))

        git_hub_device_access = cls(
            status=status,
            issue_number=issue_number,
            key_fingerprint=key_fingerprint,
        )

        return git_hub_device_access
