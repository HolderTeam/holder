from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubAccount")


@_attrs_define
class GitHubAccount:
    """A GitHub account.

    Attributes:
        account_id (int): Its numeric ID, which never changes.
        login (str): Its username, which can.
    """

    account_id: int
    login: str

    def to_dict(self) -> dict[str, Any]:
        account_id = self.account_id

        login = self.login

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "account_id": account_id,
                "login": login,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        account_id = d.pop("account_id")

        login = d.pop("login")

        git_hub_account = cls(
            account_id=account_id,
            login=login,
        )

        return git_hub_account
