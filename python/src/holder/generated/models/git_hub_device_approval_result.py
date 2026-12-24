from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.device_request_decision import DeviceRequestDecision
from ..models.git_hub_approval_outcome import GitHubApprovalOutcome

T = TypeVar("T", bound="GitHubDeviceApprovalResult")


@_attrs_define
class GitHubDeviceApprovalResult:
    """What approving a device did.

    Attributes:
        outcome (GitHubApprovalOutcome):
        decision (DeviceRequestDecision):
        login (None | str): The requester's username now; null when their account is gone.
        message (None | str): What stopped an approval that was only partly done; null otherwise.
    """

    outcome: GitHubApprovalOutcome
    decision: DeviceRequestDecision
    login: None | str
    message: None | str

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        decision = self.decision.value

        login: None | str
        login = self.login

        message: None | str
        message = self.message

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
                "decision": decision,
                "login": login,
                "message": message,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        outcome = GitHubApprovalOutcome(d.pop("outcome"))

        decision = DeviceRequestDecision(d.pop("decision"))

        def _parse_login(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        login = _parse_login(d.pop("login"))

        def _parse_message(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        message = _parse_message(d.pop("message"))

        git_hub_device_approval_result = cls(
            outcome=outcome,
            decision=decision,
            login=login,
            message=message,
        )

        return git_hub_device_approval_result
