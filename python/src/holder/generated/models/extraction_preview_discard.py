from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ExtractionPreviewDiscard")


@_attrs_define
class ExtractionPreviewDiscard:
    """Whether this request released a temporary extraction preview.

    Attributes:
        discarded (bool): False when the preview was absent, belonged to another project, or was being saved.
    """

    discarded: bool

    def to_dict(self) -> dict[str, Any]:
        discarded = self.discarded

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "discarded": discarded,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        discarded = d.pop("discarded")

        extraction_preview_discard = cls(
            discarded=discarded,
        )

        return extraction_preview_discard
