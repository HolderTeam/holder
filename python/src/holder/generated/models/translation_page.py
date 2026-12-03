from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TranslationPage")


@_attrs_define
class TranslationPage:
    """Text translated from one page of the pinned extraction.

    Attributes:
        source_page_number (int): The one-based page number in the pinned extraction.
        text (str): The translated text for this page. It may be empty.
    """

    source_page_number: int
    text: str

    def to_dict(self) -> dict[str, Any]:
        source_page_number = self.source_page_number

        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "source_page_number": source_page_number,
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        source_page_number = d.pop("source_page_number")

        text = d.pop("text")

        translation_page = cls(
            source_page_number=source_page_number,
            text=text,
        )

        return translation_page
