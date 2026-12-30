from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_assignment import AiAssignment


T = TypeVar("T", bound="AiAssignmentPage")


@_attrs_define
class AiAssignmentPage:
    """A page of this device's Assistant assignments, newest first.

    Attributes:
        ok (bool): True on success.
        data (list[AiAssignment]): Up to twenty approvals for the requested project.
        next_cursor (str): Pass this value for older entries. Empty at the end.
    """

    ok: bool
    data: list[AiAssignment]
    next_cursor: str

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = []
        for data_item_data in self.data:
            data_item = data_item_data.to_dict()
            data.append(data_item)

        next_cursor = self.next_cursor

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "ok": ok,
                "data": data,
                "next_cursor": next_cursor,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_assignment import AiAssignment

        d = dict(src_dict)
        ok = d.pop("ok")

        data = []
        _data = d.pop("data")
        for data_item_data in _data:
            data_item = AiAssignment.from_dict(data_item_data)

            data.append(data_item)

        next_cursor = d.pop("next_cursor")

        ai_assignment_page = cls(
            ok=ok,
            data=data,
            next_cursor=next_cursor,
        )

        return ai_assignment_page
