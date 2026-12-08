from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.holder_message_type import HolderMessageType
from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="HolderMessageSummary")


@_attrs_define
class HolderMessageSummary:
    """What a message is, read without acting on it. A recovery key's payload stays sealed: importing it takes its
    password.

        Attributes:
            id (str): The message's ID.
            type_ (HolderMessageType):
            created_at (int): When the message was made, as its sender's clock had it.
            project_id (str | Unset):
            project_name (str | Unset): That project's name, as the sender named it; absent for a recovery key.
            from_device (str | Unset): The device that sent it, as the sender named it.
            device_request (DeviceRequest | Unset): A device asking to be added to a project's repository with its own SSH
                key.
    """

    id: str
    type_: HolderMessageType
    created_at: int
    project_id: str | Unset = UNSET
    project_name: str | Unset = UNSET
    from_device: str | Unset = UNSET
    device_request: DeviceRequest | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        id = self.id

        type_ = self.type_.value

        created_at = self.created_at

        project_id = self.project_id

        project_name = self.project_name

        from_device = self.from_device

        device_request: dict[str, Any] | Unset = UNSET
        if not isinstance(self.device_request, Unset):
            device_request = self.device_request.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "id": id,
                "type": type_,
                "created_at": created_at,
            }
        )
        if project_id is not UNSET:
            field_dict["project_id"] = project_id
        if project_name is not UNSET:
            field_dict["project_name"] = project_name
        if from_device is not UNSET:
            field_dict["from_device"] = from_device
        if device_request is not UNSET:
            field_dict["device_request"] = device_request

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)
        id = d.pop("id")

        type_ = HolderMessageType(d.pop("type"))

        created_at = d.pop("created_at")

        project_id = d.pop("project_id", UNSET)

        project_name = d.pop("project_name", UNSET)

        from_device = d.pop("from_device", UNSET)

        _device_request = d.pop("device_request", UNSET)
        device_request: DeviceRequest | Unset
        if isinstance(_device_request, Unset):
            device_request = UNSET
        else:
            device_request = DeviceRequest.from_dict(_device_request)

        holder_message_summary = cls(
            id=id,
            type_=type_,
            created_at=created_at,
            project_id=project_id,
            project_name=project_name,
            from_device=from_device,
            device_request=device_request,
        )

        return holder_message_summary
