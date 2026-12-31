from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AutomaticPdfTranslationNeeds")


@_attrs_define
class AutomaticPdfTranslationNeeds:
    """Model requirements for the current PDF text and Primary language.

    Attributes:
        target_language (str): The project's current Primary language.
        missing_packs (list[str]): Catalog IDs for required models that are not installed.
        unsupported_languages (list[str]): Identified source languages with no model for the target.
    """

    target_language: str
    missing_packs: list[str]
    unsupported_languages: list[str]

    def to_dict(self) -> dict[str, Any]:
        target_language = self.target_language

        missing_packs = self.missing_packs

        unsupported_languages = self.unsupported_languages

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "target_language": target_language,
                "missing_packs": missing_packs,
                "unsupported_languages": unsupported_languages,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        target_language = d.pop("target_language")

        missing_packs = cast(list[str], d.pop("missing_packs"))

        unsupported_languages = cast(list[str], d.pop("unsupported_languages"))

        automatic_pdf_translation_needs = cls(
            target_language=target_language,
            missing_packs=missing_packs,
            unsupported_languages=unsupported_languages,
        )

        return automatic_pdf_translation_needs
