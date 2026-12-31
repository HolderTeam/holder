from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="HomeDevice")


@_attrs_define
class HomeDevice:
    """A device that uses the person's Home.

    Attributes:
        device_id (str): Its ID in Home.
        name (str): What it calls itself. It can be empty.
        added_at (int): When it was added, in seconds since the Unix epoch.
        joined_at (int | None): When it first had Home's cards; null for one that never finished, which may still be
            able to open Home.
        ssh_key (None | str): The fingerprint of its own SSH key, as in SHA256:…, to find it by on a Git server; null
            when it has none.
        this_device (bool): Whether it's the one asked.
    """

    device_id: str
    name: str
    added_at: int
    joined_at: int | None
    ssh_key: None | str
    this_device: bool

    def to_dict(self) -> dict[str, Any]:
        device_id = self.device_id

        name = self.name

        added_at = self.added_at

        joined_at: int | None
        joined_at = self.joined_at

        ssh_key: None | str
        ssh_key = self.ssh_key

        this_device = self.this_device

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "device_id": device_id,
                "name": name,
                "added_at": added_at,
                "joined_at": joined_at,
                "ssh_key": ssh_key,
                "this_device": this_device,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        device_id = d.pop("device_id")

        name = d.pop("name")

        added_at = d.pop("added_at")

        def _parse_joined_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        joined_at = _parse_joined_at(d.pop("joined_at"))

        def _parse_ssh_key(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        ssh_key = _parse_ssh_key(d.pop("ssh_key"))

        this_device = d.pop("this_device")

        home_device = cls(
            device_id=device_id,
            name=name,
            added_at=added_at,
            joined_at=joined_at,
            ssh_key=ssh_key,
            this_device=this_device,
        )

        return home_device
