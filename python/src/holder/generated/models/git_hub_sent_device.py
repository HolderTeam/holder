from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_request import DeviceRequest


T = TypeVar("T", bound="GitHubSentDevice")


@_attrs_define
class GitHubSentDevice:
    """A device to add from a request that was sent by hand.

    Attributes:
        request (DeviceRequest): A device asking to be added to a project's repository with its own SSH key.
        account_id (int | None): The contributor whose device it is, so that removing them removes it too; null when
            it's nobody's on GitHub.
    """

    request: DeviceRequest
    account_id: int | None

    def to_dict(self) -> dict[str, Any]:
        request = self.request.to_dict()

        account_id: int | None
        account_id = self.account_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "request": request,
                "account_id": account_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_request import DeviceRequest

        d = dict(src_dict)
        request = DeviceRequest.from_dict(d.pop("request"))

        def _parse_account_id(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        account_id = _parse_account_id(d.pop("account_id"))

        git_hub_sent_device = cls(
            request=request,
            account_id=account_id,
        )

        return git_hub_sent_device
