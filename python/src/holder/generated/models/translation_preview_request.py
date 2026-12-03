from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TranslationPreviewRequest")


@_attrs_define
class TranslationPreviewRequest:
    """The saved extraction and language pair to translate.

    Attributes:
        extraction_id (str):
        source_language (str): The language tag for the saved source text.
        target_language (str): The desired language tag for the translated text.
    """

    extraction_id: str
    source_language: str
    target_language: str

    def to_dict(self) -> dict[str, Any]:
        extraction_id = self.extraction_id

        source_language = self.source_language

        target_language = self.target_language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "extraction_id": extraction_id,
                "source_language": source_language,
                "target_language": target_language,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        extraction_id = d.pop("extraction_id")

        source_language = d.pop("source_language")

        target_language = d.pop("target_language")

        translation_preview_request = cls(
            extraction_id=extraction_id,
            source_language=source_language,
            target_language=target_language,
        )

        return translation_preview_request
