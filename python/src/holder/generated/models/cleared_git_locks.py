from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ClearedGitLocks")


@_attrs_define
class ClearedGitLocks:
    """What clearing a project's Git lock files removed.

    Attributes:
        removed (list[str]): The lock files removed, relative to the repository's Git directory. Empty when there were
            none.
    """

    removed: list[str]

    def to_dict(self) -> dict[str, Any]:
        removed = self.removed

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "removed": removed,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        removed = cast(list[str], d.pop("removed"))

        cleared_git_locks = cls(
            removed=removed,
        )

        return cleared_git_locks
