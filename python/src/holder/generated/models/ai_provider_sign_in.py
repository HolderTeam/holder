from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from attrs import field as _attrs_field
from typing_extensions import Self

T = TypeVar("T", bound="AiProviderSignIn")


@_attrs_define
class AiProviderSignIn:
    """Progress of a provider sign-in without exposing OAuth credentials.

    Attributes:
        id (str): The opaque sign-in attempt identifier.
        status (str): One of pending, connected, cancelled, expired, or failed.
        authorization_url (None | str): The URL to open in the system browser while sign-in is pending.
        message (None | str): An optional message describing the sign-in outcome.
    """

    id: str
    status: str
    authorization_url: None | str
    message: None | str
    additional_properties: dict[str, Any] = _attrs_field(init=False, factory=dict)

    def to_dict(self) -> dict[str, Any]:
        id = self.id

        status = self.status

        authorization_url: None | str
        authorization_url = self.authorization_url

        message: None | str
        message = self.message

        field_dict: dict[str, Any] = {}
        field_dict.update(self.additional_properties)
        field_dict.update(
            {
                "id": id,
                "status": status,
                "authorization_url": authorization_url,
                "message": message,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        id = d.pop("id")

        status = d.pop("status")

        def _parse_authorization_url(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        authorization_url = _parse_authorization_url(d.pop("authorization_url"))

        def _parse_message(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        message = _parse_message(d.pop("message"))

        ai_provider_sign_in = cls(
            id=id,
            status=status,
            authorization_url=authorization_url,
            message=message,
        )

        ai_provider_sign_in.additional_properties = d
        return ai_provider_sign_in

    @property
    def additional_keys(self) -> list[str]:
        return list(self.additional_properties.keys())

    def __getitem__(self, key: str) -> Any:
        return self.additional_properties[key]

    def __setitem__(self, key: str, value: Any) -> None:
        self.additional_properties[key] = value

    def __delitem__(self, key: str) -> None:
        del self.additional_properties[key]

    def __contains__(self, key: str) -> bool:
        return key in self.additional_properties
