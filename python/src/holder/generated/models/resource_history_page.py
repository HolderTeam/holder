from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.resource_history_revision import ResourceHistoryRevision


T = TypeVar("T", bound="ResourceHistoryPage")


@_attrs_define
class ResourceHistoryPage:
    """A page of resource metadata revisions, newest first.

    Attributes:
        head_oid (None | str): The project HEAD captured for this page.
        revisions (list[ResourceHistoryRevision]): Revisions changing the resource's type, label or metadata, including
            creation and deletion.
        next_cursor (None | str): A cursor for another page. A page may be empty while more history remains.
        scan_limited (bool): Whether the Git walk reached its scan limit.
    """

    head_oid: None | str
    revisions: list[ResourceHistoryRevision]
    next_cursor: None | str
    scan_limited: bool

    def to_dict(self) -> dict[str, Any]:
        head_oid: None | str
        head_oid = self.head_oid

        revisions = []
        for revisions_item_data in self.revisions:
            revisions_item = revisions_item_data.to_dict()
            revisions.append(revisions_item)

        next_cursor: None | str
        next_cursor = self.next_cursor

        scan_limited = self.scan_limited

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "head_oid": head_oid,
                "revisions": revisions,
                "next_cursor": next_cursor,
                "scan_limited": scan_limited,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.resource_history_revision import (
            ResourceHistoryRevision,
        )

        d = dict(src_dict)

        def _parse_head_oid(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        head_oid = _parse_head_oid(d.pop("head_oid"))

        revisions = []
        _revisions = d.pop("revisions")
        for revisions_item_data in _revisions:
            revisions_item = ResourceHistoryRevision.from_dict(revisions_item_data)

            revisions.append(revisions_item)

        def _parse_next_cursor(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        next_cursor = _parse_next_cursor(d.pop("next_cursor"))

        scan_limited = d.pop("scan_limited")

        resource_history_page = cls(
            head_oid=head_oid,
            revisions=revisions,
            next_cursor=next_cursor,
            scan_limited=scan_limited,
        )

        return resource_history_page
