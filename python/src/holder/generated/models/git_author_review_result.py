from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.claim import Claim


T = TypeVar("T", bound="GitAuthorReviewResult")


@_attrs_define
class GitAuthorReviewResult:
    """The project records changed in the single review commit.

    Attributes:
        changes (list[Claim]): Withdrawn original, new preferred name and new associations, as applicable.
    """

    changes: list[Claim]

    def to_dict(self) -> dict[str, Any]:
        changes = []
        for changes_item_data in self.changes:
            changes_item = changes_item_data.to_dict()
            changes.append(changes_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "changes": changes,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim import Claim

        d = dict(src_dict)
        changes = []
        _changes = d.pop("changes")
        for changes_item_data in _changes:
            changes_item = Claim.from_dict(changes_item_data)

            changes.append(changes_item)

        git_author_review_result = cls(
            changes=changes,
        )

        return git_author_review_result
