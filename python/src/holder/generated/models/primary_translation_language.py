from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="PrimaryTranslationLanguage")


@_attrs_define
class PrimaryTranslationLanguage:
    """The daemon's device-local target for automatic translation.

    Attributes:
        language (str): The target language tag. The default is English (en).
        seed_if_unset (bool | Unset): Use this target only when the daemon has no saved Primary language. Default:
            False.
    """

    language: str
    seed_if_unset: bool | Unset = False

    def to_dict(self) -> dict[str, Any]:
        language = self.language

        seed_if_unset = self.seed_if_unset

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
            }
        )
        if seed_if_unset is not UNSET:
            field_dict["seed_if_unset"] = seed_if_unset

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        language = d.pop("language")

        seed_if_unset = d.pop("seed_if_unset", UNSET)

        primary_translation_language = cls(
            language=language,
            seed_if_unset=seed_if_unset,
        )

        return primary_translation_language
