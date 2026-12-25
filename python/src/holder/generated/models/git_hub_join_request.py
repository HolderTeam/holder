from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubJoinRequest")


@_attrs_define
class GitHubJoinRequest:
    """How to join a project.

    Attributes:
        file (None | str): The file the project came in, which names the invitation to accept: GitHub doesn't list
            invitations to Holder.
            Null when there's none to hand.
    """

    file: None | str

    def to_dict(self) -> dict[str, Any]:
        file: None | str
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

        def _parse_file(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        file = _parse_file(d.pop("file"))

        git_hub_join_request = cls(
            file=file,
        )

        return git_hub_join_request
