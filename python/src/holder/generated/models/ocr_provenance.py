from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ocr_page import OcrPage


T = TypeVar("T", bound="OcrProvenance")


@_attrs_define
class OcrProvenance:
    """Tesseract settings and source pages with recognized text.

    Attributes:
        processor_version (str): The Tesseract version used to recognize the text.
        language (str): The Tesseract language configuration used for recognition.
        pages (list[OcrPage]): Source pages whose saved text came from OCR, in source order.
    """

    processor_version: str
    language: str
    pages: list[OcrPage]

    def to_dict(self) -> dict[str, Any]:
        processor_version = self.processor_version

        language = self.language

        pages = []
        for pages_item_data in self.pages:
            pages_item = pages_item_data.to_dict()
            pages.append(pages_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "processor_version": processor_version,
                "language": language,
                "pages": pages,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ocr_page import OcrPage

        d = dict(src_dict)
        processor_version = d.pop("processor_version")

        language = d.pop("language")

        pages = []
        _pages = d.pop("pages")
        for pages_item_data in _pages:
            pages_item = OcrPage.from_dict(pages_item_data)

            pages.append(pages_item)

        ocr_provenance = cls(
            processor_version=processor_version,
            language=language,
            pages=pages,
        )

        return ocr_provenance
