from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="SearchPdfPage")


@_attrs_define
class SearchPdfPage:
    """The location of a match in a saved PDF extraction.

    Attributes:
        asset_id (str): The attached PDF's asset ID.
        filename (str): The original filename of the PDF.
        page_number (int): The one-based page position in the PDF.
    """

    asset_id: str
    filename: str
    page_number: int

    def to_dict(self) -> dict[str, Any]:
        asset_id = self.asset_id

        filename = self.filename

        page_number = self.page_number

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "asset_id": asset_id,
                "filename": filename,
                "page_number": page_number,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        asset_id = d.pop("asset_id")

        filename = d.pop("filename")

        page_number = d.pop("page_number")

        search_pdf_page = cls(
            asset_id=asset_id,
            filename=filename,
            page_number=page_number,
        )

        return search_pdf_page
