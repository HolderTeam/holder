from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.git_hub_device import GitHubDevice


T = TypeVar("T", bound="GitHubDevices")


@_attrs_define
class GitHubDevices:
    """The devices Holder added to a project's repository.

    Attributes:
        devices (list[GitHubDevice]): Those that can sync, then those that only the project still lists. Not keys added
            by hand.
        records_unread (bool): Whether the project's own list of devices couldn't be read, so one that only it names may
            be missing.
    """

    devices: list[GitHubDevice]
    records_unread: bool

    def to_dict(self) -> dict[str, Any]:
        devices = []
        for devices_item_data in self.devices:
            devices_item = devices_item_data.to_dict()
            devices.append(devices_item)

        records_unread = self.records_unread

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "devices": devices,
                "records_unread": records_unread,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_hub_device import GitHubDevice

        d = dict(src_dict)
        devices = []
        _devices = d.pop("devices")
        for devices_item_data in _devices:
            devices_item = GitHubDevice.from_dict(devices_item_data)

            devices.append(devices_item)

        records_unread = d.pop("records_unread")

        git_hub_devices = cls(
            devices=devices,
            records_unread=records_unread,
        )

        return git_hub_devices
