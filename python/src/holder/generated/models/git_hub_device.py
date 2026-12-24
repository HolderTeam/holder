from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubDevice")


@_attrs_define
class GitHubDevice:
    """A device Holder added to a project's repository.

    Attributes:
        deploy_key_id (int): Its key's ID on GitHub.
        title (None | str): Its key's title on GitHub; null when the key is gone, so the device can't sync.
        key_fingerprint (None | str): Its key's fingerprint, to compare with the one on the device: GitHub's key when it
            has one.
        login (None | str): Whose it is, by their username when it was added; null when the key doesn't say.
        device_name (None | str): The device's name; null when its request gave none.
        added_at (int | None): When it was added, in seconds since the Unix epoch; null when the project has no record
            of it.
    """

    deploy_key_id: int
    title: None | str
    key_fingerprint: None | str
    login: None | str
    device_name: None | str
    added_at: int | None

    def to_dict(self) -> dict[str, Any]:
        deploy_key_id = self.deploy_key_id

        title: None | str
        title = self.title

        key_fingerprint: None | str
        key_fingerprint = self.key_fingerprint

        login: None | str
        login = self.login

        device_name: None | str
        device_name = self.device_name

        added_at: int | None
        added_at = self.added_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "deploy_key_id": deploy_key_id,
                "title": title,
                "key_fingerprint": key_fingerprint,
                "login": login,
                "device_name": device_name,
                "added_at": added_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        deploy_key_id = d.pop("deploy_key_id")

        def _parse_title(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        title = _parse_title(d.pop("title"))

        def _parse_key_fingerprint(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        key_fingerprint = _parse_key_fingerprint(d.pop("key_fingerprint"))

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

        def _parse_added_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        added_at = _parse_added_at(d.pop("added_at"))

        git_hub_device = cls(
            deploy_key_id=deploy_key_id,
            title=title,
            key_fingerprint=key_fingerprint,
            login=login,
            device_name=device_name,
            added_at=added_at,
        )

        return git_hub_device
