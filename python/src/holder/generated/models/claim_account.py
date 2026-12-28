from __future__ import annotations

from collections.abc import Mapping
from typing import (
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.claim_account_identifier_type import ClaimAccountIdentifierType

T = TypeVar("T", bound="ClaimAccount")


@_attrs_define
class ClaimAccount:
    """An external account identifier scoped to a particular service and installation.

    Attributes:
        kind (Literal['account']): Selects an account value.
        service (str): The service, such as github or gitlab.
        host (str): The service host, such as github.com or git.example.org.
        identifier_type (ClaimAccountIdentifierType): Whether the service assigned a stable account ID or only a login
            is known.
        identifier (str): The account ID or login as text, scoped to this service and host.
    """

    kind: Literal["account"]
    service: str
    host: str
    identifier_type: ClaimAccountIdentifierType
    identifier: str

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind

        service = self.service

        host = self.host

        identifier_type = self.identifier_type.value

        identifier = self.identifier

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "service": service,
                "host": host,
                "identifier_type": identifier_type,
                "identifier": identifier,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = cast(Literal["account"], d.pop("kind"))
        if kind != "account":
            raise ValueError(f"kind must match const 'account', got '{kind}'")

        service = d.pop("service")

        host = d.pop("host")

        identifier_type = ClaimAccountIdentifierType(d.pop("identifier_type"))

        identifier = d.pop("identifier")

        claim_account = cls(
            kind=kind,
            service=service,
            host=host,
            identifier_type=identifier_type,
            identifier=identifier,
        )

        return claim_account
