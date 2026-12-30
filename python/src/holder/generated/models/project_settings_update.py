from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="ProjectSettingsUpdate")


@_attrs_define
class ProjectSettingsUpdate:
    """A change to a project's shared settings. Each field left out keeps its value.

    Attributes:
        card_titles_in_git_history (bool | Unset): Whether Git's own history names cards, files and storage locations as
            people do. This only affects changes made
            from now on: what is in the history already stays as it is.
    """

    card_titles_in_git_history: bool | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        card_titles_in_git_history = self.card_titles_in_git_history

        field_dict: dict[str, Any] = {}

        field_dict.update({})
        if card_titles_in_git_history is not UNSET:
            field_dict["card_titles_in_git_history"] = card_titles_in_git_history

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        card_titles_in_git_history = d.pop("card_titles_in_git_history", UNSET)

        project_settings_update = cls(
            card_titles_in_git_history=card_titles_in_git_history,
        )

        return project_settings_update
