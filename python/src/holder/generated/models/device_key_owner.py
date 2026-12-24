from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="DeviceKeyOwner")


@_attrs_define
class DeviceKeyOwner:
    """Whose device a deploy key is for, from its title.

    Attributes:
        deploy_key_id (int): The key's ID on the host.
        account_id (int | None): The account Holder added it for; null for a key Holder didn't title for one, such as
            one added by hand.
        login (None | str): That account's login when the key was added; null with account_id.
        device_name (None | str): The device's name; null with account_id, or when its request gave none.
    """

    deploy_key_id: int
    account_id: int | None
    login: None | str
    device_name: None | str

    def to_dict(self) -> dict[str, Any]:
        deploy_key_id = self.deploy_key_id

        account_id: int | None
        account_id = self.account_id

        login: None | str
        login = self.login

        device_name: None | str
        device_name = self.device_name

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "deploy_key_id": deploy_key_id,
                "account_id": account_id,
                "login": login,
                "device_name": device_name,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        deploy_key_id = d.pop("deploy_key_id")

        def _parse_account_id(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        account_id = _parse_account_id(d.pop("account_id"))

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

        device_key_owner = cls(
            deploy_key_id=deploy_key_id,
            account_id=account_id,
            login=login,
            device_name=device_name,
        )

        return device_key_owner
