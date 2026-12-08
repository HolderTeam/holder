from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="DeviceRequestMessageRequest")


@_attrs_define
class DeviceRequestMessageRequest:
    """A device request to write as a message.

    Attributes:
        request (DeviceRequest): A device asking to be added to a project's repository with its own SSH key.
        project_id (str | Unset):
        project_name (str | Unset): The project's name, shown to whoever opens the message.
    """

    request: DeviceRequest
    project_id: str | Unset = UNSET
    project_name: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        request = self.request.to_dict()

        project_id = self.project_id

        project_name = self.project_name

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "request": request,
            }
        )
        if project_id is not UNSET:
            field_dict["project_id"] = project_id
        if project_name is not UNSET:
            field_dict["project_name"] = project_name

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)
        request = DeviceRequest.from_dict(d.pop("request"))

        project_id = d.pop("project_id", UNSET)

        project_name = d.pop("project_name", UNSET)

        device_request_message_request = cls(
            request=request,
            project_id=project_id,
            project_name=project_name,
        )

        return device_request_message_request
