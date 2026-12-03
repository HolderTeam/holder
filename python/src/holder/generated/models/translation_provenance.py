from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="TranslationProvenance")


@_attrs_define
class TranslationProvenance:
    """How the translation was generated, with commit history recording later edits.

    Attributes:
        processor (str): The tool or provider that generated the translation.
        processor_version (str): The tool or provider version used for the translation.
        model (None | str | Unset): The model used by the processor, when recorded.
        instructions (None | str | Unset): The instructions used to guide the translation, when recorded.
        source_language (None | str | Unset): The source language tag used by the engine, when recorded.
    """

    processor: str
    processor_version: str
    model: None | str | Unset = UNSET
    instructions: None | str | Unset = UNSET
    source_language: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        processor = self.processor

        processor_version = self.processor_version

        model: None | str | Unset
        if isinstance(self.model, Unset):
            model = UNSET
        else:
            model = self.model

        instructions: None | str | Unset
        if isinstance(self.instructions, Unset):
            instructions = UNSET
        else:
            instructions = self.instructions

        source_language: None | str | Unset
        if isinstance(self.source_language, Unset):
            source_language = UNSET
        else:
            source_language = self.source_language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "processor": processor,
                "processor_version": processor_version,
            }
        )
        if model is not UNSET:
            field_dict["model"] = model
        if instructions is not UNSET:
            field_dict["instructions"] = instructions
        if source_language is not UNSET:
            field_dict["source_language"] = source_language

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        processor = d.pop("processor")

        processor_version = d.pop("processor_version")

        def _parse_model(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        model = _parse_model(d.pop("model", UNSET))

        def _parse_instructions(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        instructions = _parse_instructions(d.pop("instructions", UNSET))

        def _parse_source_language(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        source_language = _parse_source_language(d.pop("source_language", UNSET))

        translation_provenance = cls(
            processor=processor,
            processor_version=processor_version,
            model=model,
            instructions=instructions,
            source_language=source_language,
        )

        return translation_provenance
