from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ExtractionSource")


@_attrs_define
class ExtractionSource:
    """The exact asset bytes from which text was extracted.

    Attributes:
        resource_id (str):
        asset_id (str): The source asset's ID.
        plaintext_sha256 (str): The SHA-256 of the source bytes in lower-case hex.
    """

    resource_id: str
    asset_id: str
    plaintext_sha256: str

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        asset_id = self.asset_id

        plaintext_sha256 = self.plaintext_sha256

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "asset_id": asset_id,
                "plaintext_sha256": plaintext_sha256,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        asset_id = d.pop("asset_id")

        plaintext_sha256 = d.pop("plaintext_sha256")

        extraction_source = cls(
            resource_id=resource_id,
            asset_id=asset_id,
            plaintext_sha256=plaintext_sha256,
        )

        return extraction_source
