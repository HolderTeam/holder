from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubAddedDevice")


@_attrs_define
class GitHubAddedDevice:
    """A device this daemon added without asking.

    Attributes:
        project_id (str): The project it joined.
        repository (str): The project's repository.
        issue_number (int): The number of the issue that carried the request.
        login (str): Whose device it is.
        device_name (None | str): The device's name; null when it gave none.
        added_at (int): When it was added, in seconds since the Unix epoch.
    """

    project_id: str
    repository: str
    issue_number: int
    login: str
    device_name: None | str
    added_at: int

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        repository = self.repository

        issue_number = self.issue_number

        login = self.login

        device_name: None | str
        device_name = self.device_name

        added_at = self.added_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "repository": repository,
                "issue_number": issue_number,
                "login": login,
                "device_name": device_name,
                "added_at": added_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        repository = d.pop("repository")

        issue_number = d.pop("issue_number")

        login = d.pop("login")

        def _parse_device_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        device_name = _parse_device_name(d.pop("device_name"))

        added_at = d.pop("added_at")

        git_hub_added_device = cls(
            project_id=project_id,
            repository=repository,
            issue_number=issue_number,
            login=login,
            device_name=device_name,
            added_at=added_at,
        )

        return git_hub_added_device
