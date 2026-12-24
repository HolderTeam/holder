from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="GitHubDeviceDecline")


@_attrs_define
class GitHubDeviceDecline:
    """A request to decline.

    Attributes:
        request (DeviceRequest | None): What it asked, as the owner was shown it; null when it couldn't be read.
    """

    request: DeviceRequest | None

    def to_dict(self) -> dict[str, Any]:
        from ..models.device_request import DeviceRequest

        request: dict[str, Any] | None
        if isinstance(self.request, DeviceRequest):
            request = self.request.to_dict()
        else:
            request = self.request

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "request": request,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)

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

        git_hub_device_decline = cls(
            request=request,
        )

        return git_hub_device_decline
