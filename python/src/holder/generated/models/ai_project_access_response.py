from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_cloud_access import AiCloudAccess


T = TypeVar("T", bound="AiProjectAccessResponse")


@_attrs_define
class AiProjectAccessResponse:
    """Cloud AI restrictions on this device.

    Attributes:
        ok (bool): Whether the request succeeded.
        data (AiCloudAccess): Where cloud AI may be used on this device.
    """

    ok: bool
    data: AiCloudAccess

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = self.data.to_dict()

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
        from ..models.ai_cloud_access import AiCloudAccess

        d = dict(src_dict)
        ok = d.pop("ok")

        data = AiCloudAccess.from_dict(d.pop("data"))

        ai_project_access_response = cls(
            ok=ok,
            data=data,
        )

        return ai_project_access_response
