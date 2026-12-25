from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubShareFileRequest")


@_attrs_define
class GitHubShareFileRequest:
    """A project's file to make for someone.

    Attributes:
        pin (str): The password for an encrypted project's file. Ignored, and may be empty, for a plain project.
        invitation_id (int | None): The invitation waiting for them, so that their Holder can accept it; null for none.
    """

    pin: str
    invitation_id: int | None

    def to_dict(self) -> dict[str, Any]:
        pin = self.pin

        invitation_id: int | None
        invitation_id = self.invitation_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "pin": pin,
                "invitation_id": invitation_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        pin = d.pop("pin")

        def _parse_invitation_id(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        invitation_id = _parse_invitation_id(d.pop("invitation_id"))

        git_hub_share_file_request = cls(
            pin=pin,
            invitation_id=invitation_id,
        )

        return git_hub_share_file_request
