from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="TranslationPage")


@_attrs_define
class TranslationPage:
    """Text translated from one page of the pinned extraction.

    Attributes:
        source_page_number (int): The one-based page number in the pinned extraction.
        text (str): The translated text for this page. It may be empty.
        language_unclassified (bool | Unset): True when automatic translation kept this page verbatim because its
            language was inconclusive.
    """

    source_page_number: int
    text: str
    language_unclassified: bool | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        source_page_number = self.source_page_number

        text = self.text

        language_unclassified = self.language_unclassified

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "source_page_number": source_page_number,
                "text": text,
            }
        )
        if language_unclassified is not UNSET:
            field_dict["language_unclassified"] = language_unclassified

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        source_page_number = d.pop("source_page_number")

        text = d.pop("text")

        language_unclassified = d.pop("language_unclassified", UNSET)

        translation_page = cls(
            source_page_number=source_page_number,
            text=text,
            language_unclassified=language_unclassified,
        )

        return translation_page
