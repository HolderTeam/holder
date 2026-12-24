from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubContributor")


@_attrs_define
class GitHubContributor:
    """Someone who can work on a project's repository.

    Attributes:
        account_id (int): Their account's ID.
        login (str): Their username now.
        owner (bool): Whether they own the repository, so can't be removed.
    """

    account_id: int
    login: str
    owner: bool

    def to_dict(self) -> dict[str, Any]:
        account_id = self.account_id

        login = self.login

        owner = self.owner

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "account_id": account_id,
                "login": login,
                "owner": owner,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        account_id = d.pop("account_id")

        login = d.pop("login")

        owner = d.pop("owner")

        git_hub_contributor = cls(
            account_id=account_id,
            login=login,
            owner=owner,
        )

        return git_hub_contributor
