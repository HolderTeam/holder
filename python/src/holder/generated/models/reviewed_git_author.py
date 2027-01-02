from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ReviewedGitAuthor")


@_attrs_define
class ReviewedGitAuthor:
    """One recorded author pair and all live claims seen during review, including other periods.

    Attributes:
        name (str): Exact name from list_git_authors.
        email (str): Exact address from the same commit.
        expected_claim_ids (list[str]): All live git_author claim IDs for this pair in claim ID order, empty for an
            unlinked pair.
    """

    name: str
    email: str
    expected_claim_ids: list[str]

    def to_dict(self) -> dict[str, Any]:
        name = self.name

        email = self.email

        expected_claim_ids = self.expected_claim_ids

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "name": name,
                "email": email,
                "expected_claim_ids": expected_claim_ids,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        name = d.pop("name")

        email = d.pop("email")

        expected_claim_ids = cast(list[str], d.pop("expected_claim_ids"))

        reviewed_git_author = cls(
            name=name,
            email=email,
            expected_claim_ids=expected_claim_ids,
        )

        return reviewed_git_author
