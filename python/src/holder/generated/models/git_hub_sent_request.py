from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="GitHubSentRequest")


@_attrs_define
class GitHubSentRequest:
    """A device request that was sent by hand, for the owner to look at.

    Attributes:
        request (DeviceRequest): A device asking to be added to a project's repository with its own SSH key.
        key_fingerprint (str): Its key's fingerprint, to compare with the one on the device.
    """

    request: DeviceRequest
    key_fingerprint: str

    def to_dict(self) -> dict[str, Any]:
        request = self.request.to_dict()

        key_fingerprint = self.key_fingerprint

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "request": request,
                "key_fingerprint": key_fingerprint,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)
        request = DeviceRequest.from_dict(d.pop("request"))

        key_fingerprint = d.pop("key_fingerprint")

        git_hub_sent_request = cls(
            request=request,
            key_fingerprint=key_fingerprint,
        )

        return git_hub_sent_request
