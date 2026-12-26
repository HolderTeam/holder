from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubInvitation")


@_attrs_define
class GitHubInvitation:
    """An invitation that hasn't been accepted.

    Attributes:
        invitation_id (int): Its ID.
        login (str): Who was invited.
        expired (bool): Whether it can't be accepted any more. Inviting them again replaces it.
    """

    invitation_id: int
    login: str
    expired: bool

    def to_dict(self) -> dict[str, Any]:
        invitation_id = self.invitation_id

        login = self.login

        expired = self.expired

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "invitation_id": invitation_id,
                "login": login,
                "expired": expired,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        invitation_id = d.pop("invitation_id")

        login = d.pop("login")

        expired = d.pop("expired")

        git_hub_invitation = cls(
            invitation_id=invitation_id,
            login=login,
            expired=expired,
        )

        return git_hub_invitation
