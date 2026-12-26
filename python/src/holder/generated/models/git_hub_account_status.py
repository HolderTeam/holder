from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.git_hub_account import GitHubAccount


T = TypeVar("T", bound="GitHubAccountStatus")


@_attrs_define
class GitHubAccountStatus:
    """This device's GitHub sign-in.

    Attributes:
        account (GitHubAccount | None): Who is signed in; null for nobody.
        needs_sign_in (bool): Whether GitHub no longer accepts the sign-in, so the person has to sign in again. Known
            once something has
            asked GitHub since.
    """

    account: GitHubAccount | None
    needs_sign_in: bool

    def to_dict(self) -> dict[str, Any]:
        from ..models.git_hub_account import GitHubAccount

        account: dict[str, Any] | None
        if isinstance(self.account, GitHubAccount):
            account = self.account.to_dict()
        else:
            account = self.account

        needs_sign_in = self.needs_sign_in

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "account": account,
                "needs_sign_in": needs_sign_in,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_hub_account import GitHubAccount

        d = dict(src_dict)

        def _parse_account(data: object) -> GitHubAccount | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                account_type_0 = GitHubAccount.from_dict(data)

                return account_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(GitHubAccount | None, data)

        account = _parse_account(d.pop("account"))

        needs_sign_in = d.pop("needs_sign_in")

        git_hub_account_status = cls(
            account=account,
            needs_sign_in=needs_sign_in,
        )

        return git_hub_account_status
