from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="TranslationPreviewRequest")


@_attrs_define(init=False, match_args=False)
class TranslationPreviewRequest:
    """The saved extraction and language settings for a preview.

    Attributes:
        extraction_id (str):
        target_language (str): The desired language tag for the translated text.
        source_language (None | str | Unset): The source language tag. Omit it to detect the language locally on
            supported daemons.
    """

    extraction_id: str
    target_language: str
    source_language: None | str | Unset = UNSET

    __match_args__ = ("extraction_id", "source_language", "target_language")

    def __init__(
        self,
        extraction_id: str,
        source_language: None | str | Unset = UNSET,
        target_language: str | Unset = UNSET,
    ) -> None:
        if isinstance(target_language, Unset):
            raise TypeError("TranslationPreviewRequest requires target_language")
        self.__attrs_init__(
            extraction_id=extraction_id,
            target_language=target_language,
            source_language=source_language,
        )

    def to_dict(self) -> dict[str, Any]:
        extraction_id = self.extraction_id

        target_language = self.target_language

        source_language: None | str | Unset
        if isinstance(self.source_language, Unset):
            source_language = UNSET
        else:
            source_language = self.source_language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "extraction_id": extraction_id,
                "target_language": target_language,
            }
        )
        if source_language is not UNSET:
            field_dict["source_language"] = source_language

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        extraction_id = d.pop("extraction_id")

        target_language = d.pop("target_language")

        def _parse_source_language(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        source_language = _parse_source_language(d.pop("source_language", UNSET))

        translation_preview_request = cls(
            extraction_id=extraction_id,
            target_language=target_language,
            source_language=source_language,
        )

        return translation_preview_request
