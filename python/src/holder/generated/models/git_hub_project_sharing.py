from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_repository_access import GitHubRepositoryAccess

T = TypeVar("T", bound="GitHubProjectSharing")


@_attrs_define
class GitHubProjectSharing:
    """How a project can be shared over GitHub from this device.

    Attributes:
        repository (None | str): Its repository on GitHub, as owner/repo; null when its remote isn't on GitHub, or it
            has none.
        access (GitHubRepositoryAccess | None): What the signed-in account can do there; null with repository, or when
            nobody is signed in.
        automatic_approval (bool): Whether this device adds the devices of people who can push without asking. Off until
            it's turned on.
    """

    repository: None | str
    access: GitHubRepositoryAccess | None
    automatic_approval: bool

    def to_dict(self) -> dict[str, Any]:
        repository: None | str
        repository = self.repository

        access: None | str
        if isinstance(self.access, GitHubRepositoryAccess):
            access = self.access.value
        else:
            access = self.access

        automatic_approval = self.automatic_approval

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "repository": repository,
                "access": access,
                "automatic_approval": automatic_approval,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_repository(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        repository = _parse_repository(d.pop("repository"))

        def _parse_access(data: object) -> GitHubRepositoryAccess | None:
            if data is None:
                return data
            try:
                if not isinstance(data, str):
                    raise TypeError()
                access_type_0 = GitHubRepositoryAccess(data)

                return access_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(GitHubRepositoryAccess | None, data)

        access = _parse_access(d.pop("access"))

        automatic_approval = d.pop("automatic_approval")

        git_hub_project_sharing = cls(
            repository=repository,
            access=access,
            automatic_approval=automatic_approval,
        )

        return git_hub_project_sharing
