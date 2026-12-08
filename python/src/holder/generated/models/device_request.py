from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="DeviceRequest")


@_attrs_define
class DeviceRequest:
    """A device asking to be added to a project's repository with its own SSH key.

    Attributes:
        public_key (str): The device's OpenSSH public key line, without a comment.
        device_name (str | Unset): The device's name, as its owner would know it.
        repository (str | Unset): The repository as owner/repo, when the device knows it.
    """

    public_key: str
    device_name: str | Unset = UNSET
    repository: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        public_key = self.public_key

        device_name = self.device_name

        repository = self.repository

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "public_key": public_key,
            }
        )
        if device_name is not UNSET:
            field_dict["device_name"] = device_name
        if repository is not UNSET:
            field_dict["repository"] = repository

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        public_key = d.pop("public_key")

        device_name = d.pop("device_name", UNSET)

        repository = d.pop("repository", UNSET)

        device_request = cls(
            public_key=public_key,
            device_name=device_name,
            repository=repository,
        )

        return device_request
