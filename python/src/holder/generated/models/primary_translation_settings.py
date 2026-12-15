from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="PrimaryTranslationSettings")


@_attrs_define
class PrimaryTranslationSettings:
    """The current target and the daemon's available target language choices.

    Attributes:
        language (str): The target language tag. The default is English (en).
        supported_languages (list[str]): Target language tags supported by the daemon's model catalog.
    """

    language: str
    supported_languages: list[str]

    def to_dict(self) -> dict[str, Any]:
        language = self.language

        supported_languages = self.supported_languages

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "supported_languages": supported_languages,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        language = d.pop("language")

        supported_languages = cast(list[str], d.pop("supported_languages"))

        primary_translation_settings = cls(
            language=language,
            supported_languages=supported_languages,
        )

        return primary_translation_settings
