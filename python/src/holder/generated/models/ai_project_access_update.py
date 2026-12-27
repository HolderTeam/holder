from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiProjectAccessUpdate")


@_attrs_define
class AiProjectAccessUpdate:
    """Set cloud AI access for a project on this device.

    Attributes:
        project_id (str): The project to protect or unblock.
        cloud_allowed (bool): False blocks all cloud assistant runs in the project. Local access is unchanged.
    """

    project_id: str
    cloud_allowed: bool

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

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
        project_id = d.pop("project_id")

        cloud_allowed = d.pop("cloud_allowed")

        ai_project_access_update = cls(
            project_id=project_id,
            cloud_allowed=cloud_allowed,
        )

        return ai_project_access_update
