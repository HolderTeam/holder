from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ExtractionPage")


@_attrs_define
class ExtractionPage:
    """Embedded text on one page. Image-only pages have empty text.

    Attributes:
        page_number (int): The one-based position of the page in the PDF.
        text (str): The UTF-8 text extracted from the page.
    """

    page_number: int
    text: str

    def to_dict(self) -> dict[str, Any]:
        page_number = self.page_number

        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "page_number": page_number,
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        page_number = d.pop("page_number")

        text = d.pop("text")

        extraction_page = cls(
            page_number=page_number,
            text=text,
        )

        return extraction_page
