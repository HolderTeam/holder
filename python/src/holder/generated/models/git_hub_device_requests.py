from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_problem import GitHubProblem

if TYPE_CHECKING:
    from ..models.git_hub_added_device import GitHubAddedDevice
    from ..models.git_hub_hidden_repository import GitHubHiddenRepository
    from ..models.git_hub_pending_request import GitHubPendingRequest
    from ..models.git_hub_removed_device import GitHubRemovedDevice


T = TypeVar("T", bound="GitHubDeviceRequests")


@_attrs_define
class GitHubDeviceRequests:
    """Devices asking to join the projects the signed-in account administers, as last checked.

    Attributes:
        pending (list[GitHubPendingRequest]): Those waiting for the owner.
        added (list[GitHubAddedDevice]): Those added without asking since the daemon started, the latest last.
        removed (list[GitHubRemovedDevice]): Those removed since the daemon started, the latest last.
        hidden (list[GitHubHiddenRepository]): Repositories whose requests can't be found.
        checked_at (int | None): When every repository was last checked, in seconds since the Unix epoch; null for not
            yet.
        problem (GitHubProblem | None): Why the latest check couldn't finish; null when it did.
    """

    pending: list[GitHubPendingRequest]
    added: list[GitHubAddedDevice]
    removed: list[GitHubRemovedDevice]
    hidden: list[GitHubHiddenRepository]
    checked_at: int | None
    problem: GitHubProblem | None

    def to_dict(self) -> dict[str, Any]:
        pending = []
        for pending_item_data in self.pending:
            pending_item = pending_item_data.to_dict()
            pending.append(pending_item)

        added = []
        for added_item_data in self.added:
            added_item = added_item_data.to_dict()
            added.append(added_item)

        removed = []
        for removed_item_data in self.removed:
            removed_item = removed_item_data.to_dict()
            removed.append(removed_item)

        hidden = []
        for hidden_item_data in self.hidden:
            hidden_item = hidden_item_data.to_dict()
            hidden.append(hidden_item)

        checked_at: int | None
        checked_at = self.checked_at

        problem: None | str
        if isinstance(self.problem, GitHubProblem):
            problem = self.problem.value
        else:
            problem = self.problem

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "pending": pending,
                "added": added,
                "removed": removed,
                "hidden": hidden,
                "checked_at": checked_at,
                "problem": problem,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_hub_added_device import GitHubAddedDevice
        from ..models.git_hub_hidden_repository import (
            GitHubHiddenRepository,
        )
        from ..models.git_hub_pending_request import (
            GitHubPendingRequest,
        )
        from ..models.git_hub_removed_device import GitHubRemovedDevice

        d = dict(src_dict)
        pending = []
        _pending = d.pop("pending")
        for pending_item_data in _pending:
            pending_item = GitHubPendingRequest.from_dict(pending_item_data)

            pending.append(pending_item)

        added = []
        _added = d.pop("added")
        for added_item_data in _added:
            added_item = GitHubAddedDevice.from_dict(added_item_data)

            added.append(added_item)

        removed = []
        _removed = d.pop("removed")
        for removed_item_data in _removed:
            removed_item = GitHubRemovedDevice.from_dict(removed_item_data)

            removed.append(removed_item)

        hidden = []
        _hidden = d.pop("hidden")
        for hidden_item_data in _hidden:
            hidden_item = GitHubHiddenRepository.from_dict(hidden_item_data)

            hidden.append(hidden_item)

        def _parse_checked_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        checked_at = _parse_checked_at(d.pop("checked_at"))

        def _parse_problem(data: object) -> GitHubProblem | None:
            if data is None:
                return data
            try:
                if not isinstance(data, str):
                    raise TypeError()
                problem_type_0 = GitHubProblem(data)

                return problem_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(GitHubProblem | None, data)

        problem = _parse_problem(d.pop("problem"))

        git_hub_device_requests = cls(
            pending=pending,
            added=added,
            removed=removed,
            hidden=hidden,
            checked_at=checked_at,
            problem=problem,
        )

        return git_hub_device_requests
