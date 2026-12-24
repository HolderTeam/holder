from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest
    from ..models.git_hub_account import GitHubAccount


T = TypeVar("T", bound="GitHubPendingRequest")


@_attrs_define
class GitHubPendingRequest:
    """A device waiting for the owner to add it.

    Attributes:
        project_id (str): The project it asks to join.
        repository (str): The project's repository.
        issue_number (int): The number of the issue that carries the request.
        author (GitHubAccount): A GitHub account.
        request (DeviceRequest | None): What they asked; null when the issue doesn't hold one complete request, so it
            can only be declined.
        key_fingerprint (None | str): The device's key as SHA256:..., to compare with the device; null with request.
        has_access (bool): Whether the device can sync already. Approving it finishes adding it; it can't be declined.
    """

    project_id: str
    repository: str
    issue_number: int
    author: GitHubAccount
    request: DeviceRequest | None
    key_fingerprint: None | str
    has_access: bool

    def to_dict(self) -> dict[str, Any]:
        from ..models.device_request import DeviceRequest

        project_id = self.project_id

        repository = self.repository

        issue_number = self.issue_number

        author = self.author.to_dict()

        request: dict[str, Any] | None
        if isinstance(self.request, DeviceRequest):
            request = self.request.to_dict()
        else:
            request = self.request

        key_fingerprint: None | str
        key_fingerprint = self.key_fingerprint

        has_access = self.has_access

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "repository": repository,
                "issue_number": issue_number,
                "author": author,
                "request": request,
                "key_fingerprint": key_fingerprint,
                "has_access": has_access,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest
        from ..models.git_hub_account import GitHubAccount

        d = dict(src_dict)
        project_id = d.pop("project_id")

        repository = d.pop("repository")

        issue_number = d.pop("issue_number")

        author = GitHubAccount.from_dict(d.pop("author"))

        def _parse_request(data: object) -> DeviceRequest | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                request_type_0 = DeviceRequest.from_dict(data)

                return request_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(DeviceRequest | None, data)

        request = _parse_request(d.pop("request"))

        def _parse_key_fingerprint(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        key_fingerprint = _parse_key_fingerprint(d.pop("key_fingerprint"))

        has_access = d.pop("has_access")

        git_hub_pending_request = cls(
            project_id=project_id,
            repository=repository,
            issue_number=issue_number,
            author=author,
            request=request,
            key_fingerprint=key_fingerprint,
            has_access=has_access,
        )

        return git_hub_pending_request
