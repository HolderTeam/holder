from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="GitHubDeviceApproval")


@_attrs_define
class GitHubDeviceApproval:
    """A request to approve, as the owner was shown it. It isn't added if it has changed since.

    Attributes:
        author_id (int): The ID of the account that asked.
        request (DeviceRequest): A device asking to be added to a project's repository with its own SSH key.
    """

    author_id: int
    request: DeviceRequest

    def to_dict(self) -> dict[str, Any]:
        author_id = self.author_id

        request = self.request.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "author_id": author_id,
                "request": request,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)
        author_id = d.pop("author_id")

        request = DeviceRequest.from_dict(d.pop("request"))

        git_hub_device_approval = cls(
            author_id=author_id,
            request=request,
        )

        return git_hub_device_approval
