from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_project_cloud_access import AiProjectCloudAccess


T = TypeVar("T", bound="AiCloudAccess")


@_attrs_define
class AiCloudAccess:
    """Where cloud AI may be used on this device.

    Attributes:
        cloud_allowed (bool): Whether projects without a choice of their own, and runs outside any project, allow
            explicit cloud runs.
        projects (list[AiProjectCloudAccess]): The projects with a choice of their own.
    """

    cloud_allowed: bool
    projects: list[AiProjectCloudAccess]

    def to_dict(self) -> dict[str, Any]:
        cloud_allowed = self.cloud_allowed

        projects = []
        for projects_item_data in self.projects:
            projects_item = projects_item_data.to_dict()
            projects.append(projects_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "cloud_allowed": cloud_allowed,
                "projects": projects,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_project_cloud_access import (
            AiProjectCloudAccess,
        )

        d = dict(src_dict)
        cloud_allowed = d.pop("cloud_allowed")

        projects = []
        _projects = d.pop("projects")
        for projects_item_data in _projects:
            projects_item = AiProjectCloudAccess.from_dict(projects_item_data)

            projects.append(projects_item)

        ai_cloud_access = cls(
            cloud_allowed=cloud_allowed,
            projects=projects,
        )

        return ai_cloud_access
