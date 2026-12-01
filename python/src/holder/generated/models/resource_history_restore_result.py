from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ResourceHistoryRestoreResult")


@_attrs_define
class ResourceHistoryRestoreResult:
    """A new commit restoring an existing resource's saved descriptive metadata.

    Attributes:
        resource_id (str):
        restored_from_oid (str): The full commit ID of the selected metadata snapshot.
        result_oid (str): The full commit ID created by restoring it.
    """

    resource_id: str
    restored_from_oid: str
    result_oid: str

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        restored_from_oid = self.restored_from_oid

        result_oid = self.result_oid

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "restored_from_oid": restored_from_oid,
                "result_oid": result_oid,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        restored_from_oid = d.pop("restored_from_oid")

        result_oid = d.pop("result_oid")

        resource_history_restore_result = cls(
            resource_id=resource_id,
            restored_from_oid=restored_from_oid,
            result_oid=result_oid,
        )

        return resource_history_restore_result
