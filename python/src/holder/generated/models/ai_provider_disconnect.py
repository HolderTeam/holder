from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from attrs import field as _attrs_field
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_provider_account import AiProviderAccount


T = TypeVar("T", bound="AiProviderDisconnect")


@_attrs_define
class AiProviderDisconnect:
    """The local disconnect outcome.

    Attributes:
        accounts (list[AiProviderAccount]): The remaining connected accounts.
        revocation_confirmed (bool): Whether remote revocation was confirmed or no renewable credential remained.
    """

    accounts: list[AiProviderAccount]
    revocation_confirmed: bool
    additional_properties: dict[str, Any] = _attrs_field(init=False, factory=dict)

    def to_dict(self) -> dict[str, Any]:
        accounts = []
        for accounts_item_data in self.accounts:
            accounts_item = accounts_item_data.to_dict()
            accounts.append(accounts_item)

        revocation_confirmed = self.revocation_confirmed

        field_dict: dict[str, Any] = {}
        field_dict.update(self.additional_properties)
        field_dict.update(
            {
                "accounts": accounts,
                "revocation_confirmed": revocation_confirmed,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_provider_account import AiProviderAccount

        d = dict(src_dict)
        accounts = []
        _accounts = d.pop("accounts")
        for accounts_item_data in _accounts:
            accounts_item = AiProviderAccount.from_dict(accounts_item_data)

            accounts.append(accounts_item)

        revocation_confirmed = d.pop("revocation_confirmed")

        ai_provider_disconnect = cls(
            accounts=accounts,
            revocation_confirmed=revocation_confirmed,
        )

        ai_provider_disconnect.additional_properties = d
        return ai_provider_disconnect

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
