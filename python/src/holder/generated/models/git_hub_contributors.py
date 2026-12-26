from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.device_key_owner import DeviceKeyOwner
    from ..models.git_hub_account import GitHubAccount
    from ..models.git_hub_contributor import GitHubContributor
    from ..models.git_hub_invitation import GitHubInvitation


T = TypeVar("T", bound="GitHubContributors")


@_attrs_define
class GitHubContributors:
    """Who can work on a project's repository.

    Attributes:
        members (list[GitHubContributor]): The repository's own collaborators, the owner first. Not those with access
            through an organization.
        invitations (list[GitHubInvitation]): Invitations not accepted yet.
        devices_still_syncing (list[DeviceKeyOwner]): Devices with keys of their own, which can still sync although
            their person can't push any more. Removing that
            person stops them.
        still_listed (list[GitHubAccount]): People who have no access any more, but whose devices the project itself
            still lists. Removing them again
            finishes that.
    """

    members: list[GitHubContributor]
    invitations: list[GitHubInvitation]
    devices_still_syncing: list[DeviceKeyOwner]
    still_listed: list[GitHubAccount]

    def to_dict(self) -> dict[str, Any]:
        members = []
        for members_item_data in self.members:
            members_item = members_item_data.to_dict()
            members.append(members_item)

        invitations = []
        for invitations_item_data in self.invitations:
            invitations_item = invitations_item_data.to_dict()
            invitations.append(invitations_item)

        devices_still_syncing = []
        for devices_still_syncing_item_data in self.devices_still_syncing:
            devices_still_syncing_item = devices_still_syncing_item_data.to_dict()
            devices_still_syncing.append(devices_still_syncing_item)

        still_listed = []
        for still_listed_item_data in self.still_listed:
            still_listed_item = still_listed_item_data.to_dict()
            still_listed.append(still_listed_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "members": members,
                "invitations": invitations,
                "devices_still_syncing": devices_still_syncing,
                "still_listed": still_listed,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.device_key_owner import DeviceKeyOwner
        from ..models.git_hub_account import GitHubAccount
        from ..models.git_hub_contributor import GitHubContributor
        from ..models.git_hub_invitation import GitHubInvitation

        d = dict(src_dict)
        members = []
        _members = d.pop("members")
        for members_item_data in _members:
            members_item = GitHubContributor.from_dict(members_item_data)

            members.append(members_item)

        invitations = []
        _invitations = d.pop("invitations")
        for invitations_item_data in _invitations:
            invitations_item = GitHubInvitation.from_dict(invitations_item_data)

            invitations.append(invitations_item)

        devices_still_syncing = []
        _devices_still_syncing = d.pop("devices_still_syncing")
        for devices_still_syncing_item_data in _devices_still_syncing:
            devices_still_syncing_item = DeviceKeyOwner.from_dict(
                devices_still_syncing_item_data
            )

            devices_still_syncing.append(devices_still_syncing_item)

        still_listed = []
        _still_listed = d.pop("still_listed")
        for still_listed_item_data in _still_listed:
            still_listed_item = GitHubAccount.from_dict(still_listed_item_data)

            still_listed.append(still_listed_item)

        git_hub_contributors = cls(
            members=members,
            invitations=invitations,
            devices_still_syncing=devices_still_syncing,
            still_listed=still_listed,
        )

        return git_hub_contributors
