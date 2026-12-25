"""Operations for sharing a project over GitHub, all served by the daemon alone."""

from typing import Annotated

from fastapi import Body, Path, Query

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import (
    GitHubAccountStatus,
    GitHubAutomaticApproval,
    GitHubCancellationResult,
    GitHubContributorRemoval,
    GitHubContributors,
    GitHubDeviceAccess,
    GitHubDeviceAccessMessage,
    GitHubDeviceApproval,
    GitHubDeviceApprovalResult,
    GitHubDeviceDecline,
    GitHubDeviceDeclineResult,
    GitHubDeviceRemoval,
    GitHubDeviceRequests,
    GitHubDevices,
    GitHubInvitationRequest,
    GitHubInvitationResult,
    GitHubJoinRequest,
    GitHubJoinResult,
    GitHubProjectSharing,
    GitHubSentDevice,
    GitHubSentRequest,
    GitHubSentRequestText,
    GitHubSetupResult,
    GitHubShareFile,
    GitHubShareFileRequest,
    GitHubSignIn,
)


def register(contract: Contract) -> None:
    @contract.route("GET", "/github/account", core=False, responses={
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def get_github_account() -> GitHubAccountStatus:
        """Read who is signed in to GitHub on this device"""

    @contract.route("DELETE", "/github/account", core=False, responses={
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def sign_out_of_github() -> GitHubAccountStatus:
        """Sign out of GitHub on this device

        GitHub keeps the authorization until the person removes it in their settings there. Projects on
        GitHub go on syncing only if an SSH key on this device can reach them.
        """

    @contract.route("POST", "/github/sign-in", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def start_github_sign_in() -> GitHubSignIn:
        """Start signing in to GitHub

        Gives a code for the person to type on github.com. The daemon waits for that; read the attempt to follow it.
        An attempt still waiting is returned as it is.
        """

    @contract.route("GET", "/github/sign-in/{attempt_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "It isn't the latest sign-in attempt"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def get_github_sign_in(attempt_id: Annotated[str, Path()]) -> GitHubSignIn:
        """Read how a sign-in attempt stands"""

    @contract.route("DELETE", "/github/sign-in/{attempt_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "It isn't the latest sign-in attempt"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def cancel_github_sign_in(attempt_id: Annotated[str, Path()]) -> GitHubSignIn:
        """Cancel a sign-in attempt

        One that is over already is returned as it is.
        """

    @contract.route("GET", "/github/device-requests", core=False, responses={
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def list_github_device_requests(
        project_id: Annotated[str | None, Query(description="Only this project's.")] = None,
    ) -> GitHubDeviceRequests:
        """List devices asking to join shared projects

        As the daemon last found them. It checks every few minutes.
        """

    @contract.route("POST", "/github/device-requests/check", core=False, responses={
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def check_github_device_requests() -> GitHubDeviceRequests:
        """Look for device requests now

        Such as after signing in, or when the owner opens the list. Adds devices where automatic approval is on.
        """

    @contract.route("GET", "/projects/{project_id}/github", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def get_project_github_sharing(project_id: Annotated[str, Path()]) -> GitHubProjectSharing:
        """Read how a project can be shared over GitHub"""

    @contract.route("PUT", "/projects/{project_id}/github/automatic-approval", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def set_github_automatic_approval(
        project_id: Annotated[str, Path()], request: Annotated[GitHubAutomaticApproval, Body()],
    ) -> GitHubAutomaticApproval:
        """Set whether this device adds devices to a project's repository without asking

        The choice is for the project's repository now: a project whose remote changes has to be asked about again.
        """

    @contract.route("GET", "/projects/{project_id}/github/contributors", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def list_github_contributors(project_id: Annotated[str, Path()]) -> GitHubContributors:
        """List who can work on a project's repository"""

    @contract.route("POST", "/projects/{project_id}/github/invitations", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def invite_github_contributor(
        project_id: Annotated[str, Path()], request: Annotated[GitHubInvitationRequest, Body()],
    ) -> GitHubInvitationResult:
        """Invite someone to a project's repository

        Never sends a second invitation, nor changes the role of someone who can already push.
        """

    @contract.route("DELETE", "/projects/{project_id}/github/invitations/{invitation_id}", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def cancel_github_invitation(
        project_id: Annotated[str, Path()],
        invitation_id: Annotated[str, Path()],
        login: Annotated[str, Query(description="Who was invited, to tell whether they accepted it first.")],
    ) -> GitHubCancellationResult:
        """Cancel an invitation"""

    @contract.route("DELETE", "/projects/{project_id}/github/contributors/{account_id}", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def remove_github_contributor(
        project_id: Annotated[str, Path()], account_id: Annotated[str, Path()],
    ) -> GitHubContributorRemoval:
        """Remove someone from a project's repository, with their devices

        Deletes the keys of their devices and nobody else's, once GitHub confirms that they can't push. What they have
        already synced stays with them. Removing them again finishes a removal that was only partly done.
        """

    @contract.route("GET", "/projects/{project_id}/github/devices", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def list_github_devices(project_id: Annotated[str, Path()]) -> GitHubDevices:
        """List the devices Holder added to a project's repository

        What a key on GitHub says is given over the project's record of it, which anyone who can push can change.
        """

    @contract.route("POST", "/projects/{project_id}/github/devices/read", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def read_github_sent_request(
        project_id: Annotated[str, Path()],
        request: Annotated[GitHubSentRequestText, Body()],
    ) -> GitHubSentRequest:
        """Read a device request that was sent by hand

        Changes nothing. A request for another repository is refused.
        """

    @contract.route("POST", "/projects/{project_id}/github/devices", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def add_github_sent_device(
        project_id: Annotated[str, Path()],
        request: Annotated[GitHubSentDevice, Body()],
    ) -> GitHubDeviceApprovalResult:
        """Add a device from a request that was sent by hand"""

    @contract.route("DELETE", "/projects/{project_id}/github/devices/{deploy_key_id}", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def remove_github_device(
        project_id: Annotated[str, Path()],
        deploy_key_id: Annotated[str, Path()],
        only_if_left_over: Annotated[bool, Query(
            description="Keep it if its person can push now, as for a device listed as still syncing.",
        )] = False,
    ) -> GitHubDeviceRemoval:
        """Remove a device's access to a project's repository, and its record in the project"""

    @contract.route("POST", "/projects/{project_id}/github/device-requests/{issue_number}/approve", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, the project isn't on GitHub, or the key is in use elsewhere"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def approve_github_device_request(
        project_id: Annotated[str, Path()],
        issue_number: Annotated[str, Path()],
        request: Annotated[GitHubDeviceApproval, Body()],
    ) -> GitHubDeviceApprovalResult:
        """Add a device to a project's repository, as its owner was shown it

        Checks the request with GitHub again, adds the device's key, records it in the project and closes the request.
        """

    @contract.route("POST", "/projects/{project_id}/github/device-requests/{issue_number}/decline", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def decline_github_device_request(
        project_id: Annotated[str, Path()],
        issue_number: Annotated[str, Path()],
        request: Annotated[GitHubDeviceDecline, Body()],
    ) -> GitHubDeviceDeclineResult:
        """Close a device's request without adding it"""

    @contract.route("POST", "/projects/{project_id}/github/repository", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project syncs somewhere else"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def set_up_github_repository(project_id: Annotated[str, Path()]) -> GitHubSetupResult:
        """Give a project a private repository on the signed-in account

        Makes the repository and sets it as the project's remote. Sync the project afterwards to fill it. Repeating this
        after a failure uses the repository already made. A project already on GitHub keeps the repository it has.
        """

    @contract.route("POST", "/projects/{project_id}/github/share-file", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def write_github_share_file(
        project_id: Annotated[str, Path()], request: Annotated[GitHubShareFileRequest, Body()],
    ) -> GitHubShareFile:
        """Make a project's file for someone invited to its repository

        The same file as exporting a recovery token, which also names their invitation. Asks GitHub nothing.
        """

    @contract.route("POST", "/projects/{project_id}/github/join", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def join_github_project(
        project_id: Annotated[str, Path()], request: Annotated[GitHubJoinRequest, Body()],
    ) -> GitHubJoinResult:
        """Join a project someone shared with the signed-in account

        Accepts the invitation to its repository, if one is waiting. Sync the project afterwards to get its cards.
        """

    @contract.route("GET", "/projects/{project_id}/github/device-access", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def get_github_device_access(project_id: Annotated[str, Path()]) -> GitHubDeviceAccess:
        """Read how this device's request to join a project's repository stands"""

    @contract.route("POST", "/projects/{project_id}/github/device-access/request", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def request_github_device_access(project_id: Annotated[str, Path()]) -> GitHubDeviceAccess:
        """Ask the owner of a project's repository to add this device

        For someone who can push to it. Files an issue for the owner's Holder to find, with a key this device makes for
        that repository and then syncs it with. A request that's still open is used again.
        """

    @contract.route("POST", "/projects/{project_id}/github/device-access/message", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def write_github_device_access_message(project_id: Annotated[str, Path()]) -> GitHubDeviceAccessMessage:
        """Write this device's request to join a project's repository, to send by hand

        Needs no GitHub sign-in.
        """
