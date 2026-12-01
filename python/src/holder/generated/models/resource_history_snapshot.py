from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.resource_history_metadata import ResourceHistoryMetadata


T = TypeVar("T", bound="ResourceHistorySnapshot")


@_attrs_define
class ResourceHistorySnapshot:
    """A resource's descriptive metadata at one saved revision.

    Attributes:
        resource_id (str):
        oid (str): The full commit ID.
        snapshot (None | ResourceHistoryMetadata): The saved type, label and metadata, or null if the resource did not
            exist at the commit.
    """

    resource_id: str
    oid: str
    snapshot: None | ResourceHistoryMetadata

    def to_dict(self) -> dict[str, Any]:
        from ..models.resource_history_metadata import (
            ResourceHistoryMetadata,
        )

        resource_id = self.resource_id

        oid = self.oid

        snapshot: dict[str, Any] | None
        if isinstance(self.snapshot, ResourceHistoryMetadata):
            snapshot = self.snapshot.to_dict()
        else:
            snapshot = self.snapshot

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "oid": oid,
                "snapshot": snapshot,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.resource_history_metadata import (
            ResourceHistoryMetadata,
        )

        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        oid = d.pop("oid")

        def _parse_snapshot(data: object) -> None | ResourceHistoryMetadata:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                snapshot_type_0 = ResourceHistoryMetadata.from_dict(data)

                return snapshot_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(None | ResourceHistoryMetadata, data)

        snapshot = _parse_snapshot(d.pop("snapshot"))

        resource_history_snapshot = cls(
            resource_id=resource_id,
            oid=oid,
            snapshot=snapshot,
        )

        return resource_history_snapshot
