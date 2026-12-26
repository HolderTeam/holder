from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubInvitationRequest")


@_attrs_define
class GitHubInvitationRequest:
    """Someone to invite.

    Attributes:
        login (str): Their GitHub username.
    """

    login: str

    def to_dict(self) -> dict[str, Any]:
        login = self.login

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "login": login,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        login = d.pop("login")

        git_hub_invitation_request = cls(
            login=login,
        )

        return git_hub_invitation_request
