from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.home_invitation_status import HomeInvitationStatus

if TYPE_CHECKING:
    from ..models.home_to_join import HomeToJoin


T = TypeVar("T", bound="HomeInvitation")


@_attrs_define
class HomeInvitation:
    """An attempt to add a device to Home.

    Attributes:
        invitation_id (str): The attempt's ID.
        status (HomeInvitationStatus):
        code (None | str): What the QR code says; null before there is one, and once it can't be used. Whoever has it
            can ask to join.
        home (HomeToJoin | None): What the code says of Home; null before there is a code.
        device_name (None | str): What the device that asked calls itself, which can be anything; null when it hasn't
            said.
        wrong_number (bool): Whether the last number typed was wrong.
        expires_at (int | None): When the code stops working, in seconds since the Unix epoch; null before there is one.
        message (None | str): What failed, or what is in the way while Holder keeps trying; null otherwise.
    """

    invitation_id: str
    status: HomeInvitationStatus
    code: None | str
    home: HomeToJoin | None
    device_name: None | str
    wrong_number: bool
    expires_at: int | None
    message: None | str

    def to_dict(self) -> dict[str, Any]:
        from ..models.home_to_join import HomeToJoin

        invitation_id = self.invitation_id

        status = self.status.value

        code: None | str
        code = self.code

        home: dict[str, Any] | None
        if isinstance(self.home, HomeToJoin):
            home = self.home.to_dict()
        else:
            home = self.home

        device_name: None | str
        device_name = self.device_name

        wrong_number = self.wrong_number

        expires_at: int | None
        expires_at = self.expires_at

        message: None | str
        message = self.message

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "invitation_id": invitation_id,
                "status": status,
                "code": code,
                "home": home,
                "device_name": device_name,
                "wrong_number": wrong_number,
                "expires_at": expires_at,
                "message": message,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.home_to_join import HomeToJoin

        d = dict(src_dict)
        invitation_id = d.pop("invitation_id")

        status = HomeInvitationStatus(d.pop("status"))

        def _parse_code(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        code = _parse_code(d.pop("code"))

        def _parse_home(data: object) -> HomeToJoin | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                home_type_0 = HomeToJoin.from_dict(data)

                return home_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(HomeToJoin | None, data)

        home = _parse_home(d.pop("home"))

        def _parse_device_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        device_name = _parse_device_name(d.pop("device_name"))

        wrong_number = d.pop("wrong_number")

        def _parse_expires_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        expires_at = _parse_expires_at(d.pop("expires_at"))

        def _parse_message(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        message = _parse_message(d.pop("message"))

        home_invitation = cls(
            invitation_id=invitation_id,
            status=status,
            code=code,
            home=home,
            device_name=device_name,
            wrong_number=wrong_number,
            expires_at=expires_at,
            message=message,
        )

        return home_invitation
