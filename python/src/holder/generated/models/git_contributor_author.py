from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitContributorAuthor")


@_attrs_define
class GitContributorAuthor:
    """One exact Git author pair in a contributor's share of this page.

    Attributes:
        name (str): Recorded Git name.
        email (str): Recorded Git address.
        commit_count (int): Commits attributed to this group under this pair on this page.
        example_oid (str): First commit seen for the pair in this group, in Git walk order.
        example_authored_at (int): Use this author time with resolve_git_author to check the example.
    """

    name: str
    email: str
    commit_count: int
    example_oid: str
    example_authored_at: int

    def to_dict(self) -> dict[str, Any]:
        name = self.name

        email = self.email

        commit_count = self.commit_count

        example_oid = self.example_oid

        example_authored_at = self.example_authored_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "name": name,
                "email": email,
                "commit_count": commit_count,
                "example_oid": example_oid,
                "example_authored_at": example_authored_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        name = d.pop("name")

        email = d.pop("email")

        commit_count = d.pop("commit_count")

        example_oid = d.pop("example_oid")

        example_authored_at = d.pop("example_authored_at")

        git_contributor_author = cls(
            name=name,
            email=email,
            commit_count=commit_count,
            example_oid=example_oid,
            example_authored_at=example_authored_at,
        )

        return git_contributor_author
