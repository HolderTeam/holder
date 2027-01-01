from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="HomeToJoin")


@_attrs_define
class HomeToJoin:
    """Where a code would have a device join a Home. Show it on both devices, for the person to compare. That helps
    against a mistake, not against somebody else's code, which can say anything.

        Attributes:
            address (str): Home's Git address.
            server (str): The server in that address, with any port. Show it by itself: the rest can be made to look like
                another's.
            account (None | str): Whose it is on GitHub; null for another server.
            computer (None | str): What the device that shows the code calls itself; null when it hasn't said.
            home_code (None | str): The end of Home's ID, in groups of four; null when the code doesn't say.
    """

    address: str
    server: str
    account: None | str
    computer: None | str
    home_code: None | str

    def to_dict(self) -> dict[str, Any]:
        address = self.address

        server = self.server

        account: None | str
        account = self.account

        computer: None | str
        computer = self.computer

        home_code: None | str
        home_code = self.home_code

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "address": address,
                "server": server,
                "account": account,
                "computer": computer,
                "home_code": home_code,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        address = d.pop("address")

        server = d.pop("server")

        def _parse_account(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        account = _parse_account(d.pop("account"))

        def _parse_computer(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        computer = _parse_computer(d.pop("computer"))

        def _parse_home_code(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        home_code = _parse_home_code(d.pop("home_code"))

        home_to_join = cls(
            address=address,
            server=server,
            account=account,
            computer=computer,
            home_code=home_code,
        )

        return home_to_join
