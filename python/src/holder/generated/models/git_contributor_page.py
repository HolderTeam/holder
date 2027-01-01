from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.git_contributor import GitContributor


T = TypeVar("T", bound="GitContributorPage")


@_attrs_define
class GitContributorPage:
    """A bounded portion of the contributor directory, grouped after resolving individual commits.

    Attributes:
        head_oid (None | str): Project HEAD for this walk, null for an empty repository.
        items (list[GitContributor]): Groups in order of first appearance. A group may continue on another page.
        next_cursor (None | str): Resume at the same HEAD. Restart from the first page if the project changed.
    """

    head_oid: None | str
    items: list[GitContributor]
    next_cursor: None | str

    def to_dict(self) -> dict[str, Any]:
        head_oid: None | str
        head_oid = self.head_oid

        items = []
        for items_item_data in self.items:
            items_item = items_item_data.to_dict()
            items.append(items_item)

        next_cursor: None | str
        next_cursor = self.next_cursor

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "head_oid": head_oid,
                "items": items,
                "next_cursor": next_cursor,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_contributor import GitContributor

        d = dict(src_dict)

        def _parse_head_oid(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        head_oid = _parse_head_oid(d.pop("head_oid"))

        items = []
        _items = d.pop("items")
        for items_item_data in _items:
            items_item = GitContributor.from_dict(items_item_data)

            items.append(items_item)

        def _parse_next_cursor(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        next_cursor = _parse_next_cursor(d.pop("next_cursor"))

        git_contributor_page = cls(
            head_oid=head_oid,
            items=items,
            next_cursor=next_cursor,
        )

        return git_contributor_page
