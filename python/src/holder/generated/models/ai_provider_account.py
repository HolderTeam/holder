from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from attrs import field as _attrs_field
from typing_extensions import Self

T = TypeVar("T", bound="AiProviderAccount")


@_attrs_define
class AiProviderAccount:
    """A provider account registered on this device.

    Attributes:
        id (str): The opaque account identifier within this provider.
        email (str): The verified email address if provided.
        active (bool): Whether the daemon selected this account for inference.
        allows_plan_use (bool): Whether this account granted permission to use its plan.
        needs_sign_in (bool): Whether a rejected or revoked credential requires the account to sign in again.
    """

    id: str
    email: str
    active: bool
    allows_plan_use: bool
    needs_sign_in: bool
    additional_properties: dict[str, Any] = _attrs_field(init=False, factory=dict)

    def to_dict(self) -> dict[str, Any]:
        id = self.id

        email = self.email

        active = self.active

        allows_plan_use = self.allows_plan_use

        needs_sign_in = self.needs_sign_in

        field_dict: dict[str, Any] = {}
        field_dict.update(self.additional_properties)
        field_dict.update(
            {
                "id": id,
                "email": email,
                "active": active,
                "allows_plan_use": allows_plan_use,
                "needs_sign_in": needs_sign_in,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        id = d.pop("id")

        email = d.pop("email")

        active = d.pop("active")

        allows_plan_use = d.pop("allows_plan_use")

        needs_sign_in = d.pop("needs_sign_in")

        ai_provider_account = cls(
            id=id,
            email=email,
            active=active,
            allows_plan_use=allows_plan_use,
            needs_sign_in=needs_sign_in,
        )

        ai_provider_account.additional_properties = d
        return ai_provider_account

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
