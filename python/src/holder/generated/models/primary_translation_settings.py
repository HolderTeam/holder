from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.project_translation_target import ProjectTranslationTarget


T = TypeVar("T", bound="PrimaryTranslationSettings")


@_attrs_define
class PrimaryTranslationSettings:
    """The current target and the daemon's available target language choices.

    Attributes:
        language (str): The target language tag. The default is English (en).
        supported_languages (list[str]): Target language tags supported by the daemon's model catalog.
        project_languages (list[ProjectTranslationTarget]): Projects with a Primary language of their own. Every other
            project uses `language`.
    """

    language: str
    supported_languages: list[str]
    project_languages: list[ProjectTranslationTarget]

    def to_dict(self) -> dict[str, Any]:
        language = self.language

        supported_languages = self.supported_languages

        project_languages = []
        for project_languages_item_data in self.project_languages:
            project_languages_item = project_languages_item_data.to_dict()
            project_languages.append(project_languages_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "supported_languages": supported_languages,
                "project_languages": project_languages,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.project_translation_target import (
            ProjectTranslationTarget,
        )

        d = dict(src_dict)
        language = d.pop("language")

        supported_languages = cast(list[str], d.pop("supported_languages"))

        project_languages = []
        _project_languages = d.pop("project_languages")
        for project_languages_item_data in _project_languages:
            project_languages_item = ProjectTranslationTarget.from_dict(
                project_languages_item_data
            )

            project_languages.append(project_languages_item)

        primary_translation_settings = cls(
            language=language,
            supported_languages=supported_languages,
            project_languages=project_languages,
        )

        return primary_translation_settings
