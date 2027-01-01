from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiProjectAccessUpdate")


@_attrs_define
class AiProjectAccessUpdate:
    """Allow or prohibit cloud AI on this device, for every project or only for one.

    Attributes:
        project_id (None | str): The project to change, or null for every project that has no choice of its own.
        cloud_allowed (bool | None): False blocks all cloud assistant runs. Local access is unchanged. Null removes a
            project's own choice, so that it
            follows the device again, and is refused without a project.
    """

    project_id: None | str
    cloud_allowed: bool | None

    def to_dict(self) -> dict[str, Any]:
        project_id: None | str
        project_id = self.project_id

        cloud_allowed: bool | None
        cloud_allowed = self.cloud_allowed

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "cloud_allowed": cloud_allowed,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_project_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        project_id = _parse_project_id(d.pop("project_id"))

        def _parse_cloud_allowed(data: object) -> bool | None:
            if data is None:
                return data
            return cast(bool | None, data)

        cloud_allowed = _parse_cloud_allowed(d.pop("cloud_allowed"))

        ai_project_access_update = cls(
            project_id=project_id,
            cloud_allowed=cloud_allowed,
        )

        return ai_project_access_update
