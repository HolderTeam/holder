from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_contributor_state import GitContributorState

if TYPE_CHECKING:
    from ..models.git_contributor_author import GitContributorAuthor


T = TypeVar("T", bound="GitContributor")


@_attrs_define
class GitContributor:
    """One project person or one unresolved pair with a particular attribution state.

    Attributes:
        state (GitContributorState): Fallback and invalid authors are never assigned to people. Ambiguous means
            competing claims.
        identity_id (None | str): The project person for a resolved group. All other groups have no person.
        display_name (None | str): Current preferred name, if available. Names are never grouping keys.
        commit_count (int): Number of commits in this group on this page, including merges.
        first_authored_at (int): Earliest author time in this group on this page.
        last_authored_at (int): Latest author time in this group on this page.
        authors (list[GitContributorAuthor]): Exact author pairs in order of first appearance in this group.
    """

    state: GitContributorState
    identity_id: None | str
    display_name: None | str
    commit_count: int
    first_authored_at: int
    last_authored_at: int
    authors: list[GitContributorAuthor]

    def to_dict(self) -> dict[str, Any]:
        state = self.state.value

        identity_id: None | str
        identity_id = self.identity_id

        display_name: None | str
        display_name = self.display_name

        commit_count = self.commit_count

        first_authored_at = self.first_authored_at

        last_authored_at = self.last_authored_at

        authors = []
        for authors_item_data in self.authors:
            authors_item = authors_item_data.to_dict()
            authors.append(authors_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "state": state,
                "identity_id": identity_id,
                "display_name": display_name,
                "commit_count": commit_count,
                "first_authored_at": first_authored_at,
                "last_authored_at": last_authored_at,
                "authors": authors,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_contributor_author import (
            GitContributorAuthor,
        )

        d = dict(src_dict)
        state = GitContributorState(d.pop("state"))

        def _parse_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        identity_id = _parse_identity_id(d.pop("identity_id"))

        def _parse_display_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        display_name = _parse_display_name(d.pop("display_name"))

        commit_count = d.pop("commit_count")

        first_authored_at = d.pop("first_authored_at")

        last_authored_at = d.pop("last_authored_at")

        authors = []
        _authors = d.pop("authors")
        for authors_item_data in _authors:
            authors_item = GitContributorAuthor.from_dict(authors_item_data)

            authors.append(authors_item)

        git_contributor = cls(
            state=state,
            identity_id=identity_id,
            display_name=display_name,
            commit_count=commit_count,
            first_authored_at=first_authored_at,
            last_authored_at=last_authored_at,
            authors=authors,
        )

        return git_contributor
