from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiProjectAccessResponse")


@_attrs_define
class AiProjectAccessResponse:
    """Cloud AI restrictions on this device.

    Attributes:
        ok (bool): Whether the request succeeded.
        data (list[str]): Project IDs where cloud AI is prohibited. Other projects allow explicit cloud runs.
    """

    ok: bool
    data: list[str]

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = self.data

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
        d = dict(src_dict)
        ok = d.pop("ok")

        data = cast(list[str], d.pop("data"))

        ai_project_access_response = cls(
            ok=ok,
            data=data,
        )

        return ai_project_access_response
