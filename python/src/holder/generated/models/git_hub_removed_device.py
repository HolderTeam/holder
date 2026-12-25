from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubRemovedDevice")


@_attrs_define
class GitHubRemovedDevice:
    """A device this daemon removed because its person can't push any more.

    Attributes:
        project_id (str): The project it was removed from.
        repository (str): The project's repository.
        login (None | str): Whose device it was; null when its key didn't say.
        device_name (None | str): The device's name; null when it gave none.
        removed_at (int): When it was removed, in seconds since the Unix epoch.
    """

    project_id: str
    repository: str
    login: None | str
    device_name: None | str
    removed_at: int

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        repository = self.repository

        login: None | str
        login = self.login

        device_name: None | str
        device_name = self.device_name

        removed_at = self.removed_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "repository": repository,
                "login": login,
                "device_name": device_name,
                "removed_at": removed_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        repository = d.pop("repository")

        def _parse_login(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        login = _parse_login(d.pop("login"))

        def _parse_device_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        device_name = _parse_device_name(d.pop("device_name"))

        removed_at = d.pop("removed_at")

        git_hub_removed_device = cls(
            project_id=project_id,
            repository=repository,
            login=login,
            device_name=device_name,
            removed_at=removed_at,
        )

        return git_hub_removed_device
