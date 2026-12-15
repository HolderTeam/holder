from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="PrimaryTranslationLanguage")


@_attrs_define
class PrimaryTranslationLanguage:
    """The daemon's device-local target for automatic translation.

    Attributes:
        language (str): The target language tag. The default is English (en).
    """

    language: str

    def to_dict(self) -> dict[str, Any]:
        language = self.language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        language = d.pop("language")

        primary_translation_language = cls(
            language=language,
        )

        return primary_translation_language
