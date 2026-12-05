from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="OcrPage")


@_attrs_define
class OcrPage:
    """A source page whose text came from OCR.

    Attributes:
        page_number (int): The one-based position of the recognized page.
    """

    page_number: int

    def to_dict(self) -> dict[str, Any]:
        page_number = self.page_number

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "page_number": page_number,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        page_number = d.pop("page_number")

        ocr_page = cls(
            page_number=page_number,
        )

        return ocr_page
