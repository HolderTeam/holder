from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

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
        account_id (int | None): The invitee's stable account ID when GitHub supplies it, distinct from the invitation
            ID.
    """

    invitation_id: int
    login: str
    expired: bool
    account_id: int | None

    def to_dict(self) -> dict[str, Any]:
        invitation_id = self.invitation_id

        login = self.login

        expired = self.expired

        account_id: int | None
        account_id = self.account_id

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "invitation_id": invitation_id,
                "login": login,
                "expired": expired,
                "account_id": account_id,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        invitation_id = d.pop("invitation_id")

        login = d.pop("login")

        expired = d.pop("expired")

        def _parse_account_id(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        account_id = _parse_account_id(d.pop("account_id"))

        git_hub_invitation = cls(
            invitation_id=invitation_id,
            login=login,
            expired=expired,
            account_id=account_id,
        )

        return git_hub_invitation
