from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubHiddenRepository")


@_attrs_define
class GitHubHiddenRepository:
    """A repository GitHub doesn't show the signed-in account, so its requests can't be found.

    If it's theirs, Holder's GitHub App isn't installed on it.

        Attributes:
            project_id (str): The project.
            repository (str): The project's repository.
    """

    project_id: str
    repository: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        repository = self.repository

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "repository": repository,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        repository = d.pop("repository")

        git_hub_hidden_repository = cls(
            project_id=project_id,
            repository=repository,
        )

        return git_hub_hidden_repository
