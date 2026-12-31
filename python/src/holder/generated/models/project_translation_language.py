from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ProjectTranslationLanguage")


@_attrs_define
class ProjectTranslationLanguage:
    """A project's own Primary language, kept on this device and never shared with the project.

    Attributes:
        language (None | str): The target language tag, or null to use the daemon's Primary language again.
    """

    language: None | str

    def to_dict(self) -> dict[str, Any]:
        language: None | str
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

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        project_translation_language = cls(
            language=language,
        )

        return project_translation_language
