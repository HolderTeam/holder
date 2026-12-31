from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ProjectTranslationTarget")


@_attrs_define
class ProjectTranslationTarget:
    """A project that has its own Primary language on this device.

    Attributes:
        project_id (str): The project it applies to.
        language (str): The project's target language tag.
    """

    project_id: str
    language: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        language = self.language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "language": language,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        language = d.pop("language")

        project_translation_target = cls(
            project_id=project_id,
            language=language,
        )

        return project_translation_target
