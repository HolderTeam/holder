from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubShareFile")


@_attrs_define
class GitHubShareFile:
    """A project's file, to send to someone.

    Attributes:
        file (str): A Holder Message (.holder) of type recovery.key.
    """

    file: str

    def to_dict(self) -> dict[str, Any]:
        file = self.file

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "file": file,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        file = d.pop("file")

        git_hub_share_file = cls(
            file=file,
        )

        return git_hub_share_file
