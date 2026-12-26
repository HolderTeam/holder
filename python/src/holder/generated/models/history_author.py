from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="HistoryAuthor")


@_attrs_define
class HistoryAuthor:
    """The author recorded on a Git commit.

    Attributes:
        name (str): The author's name.
        email (str): The author's email address.
        username (None | str): Their username on the service the project syncs with, when the address is one it gives
            accounts to stand for
            them, as GitHub and GitLab do; null otherwise.
    """

    name: str
    email: str
    username: None | str

    def to_dict(self) -> dict[str, Any]:
        name = self.name

        email = self.email

        username: None | str
        username = self.username

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "name": name,
                "email": email,
                "username": username,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        name = d.pop("name")

        email = d.pop("email")

        def _parse_username(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        username = _parse_username(d.pop("username"))

        history_author = cls(
            name=name,
            email=email,
            username=username,
        )

        return history_author
