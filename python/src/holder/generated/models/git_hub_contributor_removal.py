from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_problem import GitHubProblem
from ..models.git_hub_removal_outcome import GitHubRemovalOutcome

if TYPE_CHECKING:
    from ..models.git_hub_device_removal import GitHubDeviceRemoval


T = TypeVar("T", bound="GitHubContributorRemoval")


@_attrs_define
class GitHubContributorRemoval:
    """What removing someone did.

    Attributes:
        outcome (GitHubRemovalOutcome):
        account_gone (bool): Whether their account no longer exists, so there were only devices to remove.
        devices (list[GitHubDeviceRemoval]): What became of each of their devices.
        records_unread (bool): Whether the project's own list of devices couldn't be read, so a device only it names may
            have been missed.
        problem (GitHubProblem | None): What went wrong, when it's unconfirmed or not every device could be checked or
            removed. Removing them again
            finishes it.
    """

    outcome: GitHubRemovalOutcome
    account_gone: bool
    devices: list[GitHubDeviceRemoval]
    records_unread: bool
    problem: GitHubProblem | None

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        account_gone = self.account_gone

        devices = []
        for devices_item_data in self.devices:
            devices_item = devices_item_data.to_dict()
            devices.append(devices_item)

        records_unread = self.records_unread

        problem: None | str
        if isinstance(self.problem, GitHubProblem):
            problem = self.problem.value
        else:
            problem = self.problem

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
                "account_gone": account_gone,
                "devices": devices,
                "records_unread": records_unread,
                "problem": problem,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_hub_device_removal import GitHubDeviceRemoval

        d = dict(src_dict)
        outcome = GitHubRemovalOutcome(d.pop("outcome"))

        account_gone = d.pop("account_gone")

        devices = []
        _devices = d.pop("devices")
        for devices_item_data in _devices:
            devices_item = GitHubDeviceRemoval.from_dict(devices_item_data)

            devices.append(devices_item)

        records_unread = d.pop("records_unread")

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

        git_hub_contributor_removal = cls(
            outcome=outcome,
            account_gone=account_gone,
            devices=devices,
            records_unread=records_unread,
            problem=problem,
        )

        return git_hub_contributor_removal
