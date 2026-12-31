from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.recovery_token_export_request_purpose import (
    RecoveryTokenExportRequestPurpose,
)
from ..types import UNSET, Unset

T = TypeVar("T", bound="RecoveryTokenExportRequest")


@_attrs_define
class RecoveryTokenExportRequest:
    """Password for the file, and who the file is for.

    Attributes:
        pin (str): Password that will open the file, as typed: Core ignores spaces, invisible characters and the case of
            A to Z. At
            least 12 characters without those. Ignored, and may be empty, for a plain project, whose file holds no key.
        purpose (RecoveryTokenExportRequestPurpose | Unset): Share for a file someone else will open, which a Home never
            has: a Conflict. Recover for one its owner keeps, to
            open the project again on a device of their own. Default: RecoveryTokenExportRequestPurpose.SHARE.
    """

    pin: str
    purpose: RecoveryTokenExportRequestPurpose | Unset = (
        RecoveryTokenExportRequestPurpose.SHARE
    )

    def to_dict(self) -> dict[str, Any]:
        pin = self.pin

        purpose: str | Unset = UNSET
        if not isinstance(self.purpose, Unset):
            purpose = self.purpose.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "pin": pin,
            }
        )
        if purpose is not UNSET:
            field_dict["purpose"] = purpose

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        pin = d.pop("pin")

        _purpose = d.pop("purpose", UNSET)
        purpose: RecoveryTokenExportRequestPurpose | Unset
        if isinstance(_purpose, Unset):
            purpose = UNSET
        else:
            purpose = RecoveryTokenExportRequestPurpose(_purpose)

        recovery_token_export_request = cls(
            pin=pin,
            purpose=purpose,
        )

        return recovery_token_export_request
