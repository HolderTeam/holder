from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_tag_permission import AiTagPermission


T = TypeVar("T", bound="AiTagPermissions")


@_attrs_define
class AiTagPermissions:
    """The current assignment on this device, or an empty list.

    Attributes:
        ok (bool): Whether the operation succeeded.
        data (list[AiTagPermission]): At most one assignment. A preview grants no permission.
    """

    ok: bool
    data: list[AiTagPermission]

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = []
        for data_item_data in self.data:
            data_item = data_item_data.to_dict()
            data.append(data_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "ok": ok,
                "data": data,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_tag_permission import AiTagPermission

        d = dict(src_dict)
        ok = d.pop("ok")

        data = []
        _data = d.pop("data")
        for data_item_data in _data:
            data_item = AiTagPermission.from_dict(data_item_data)

            data.append(data_item)

        ai_tag_permissions = cls(
            ok=ok,
            data=data,
        )

        return ai_tag_permissions
