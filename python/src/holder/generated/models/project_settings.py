from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ProjectSettings")


@_attrs_define
class ProjectSettings:
    """What a project's people chose for it. The choices are part of the project, so everyone who has it shares them.
    Each is off until somebody turns it on.

        Attributes:
            card_titles_in_git_history (bool): Whether Git's own history names cards, files and storage locations as people
                do, rather than by ID. A Git server
                can read those names, even in an encrypted project. A project that isn't encrypted always has them.
    """

    card_titles_in_git_history: bool

    def to_dict(self) -> dict[str, Any]:
        card_titles_in_git_history = self.card_titles_in_git_history

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_titles_in_git_history": card_titles_in_git_history,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        card_titles_in_git_history = d.pop("card_titles_in_git_history")

        project_settings = cls(
            card_titles_in_git_history=card_titles_in_git_history,
        )

        return project_settings
