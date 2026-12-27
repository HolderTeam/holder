"""Operations for sharing a project over GitHub, all served by the daemon alone."""

from typing import Annotated

from fastapi import Body, Path, Query

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import (
    GitHubAccountStatus,
    GitHubCancellationResult,
    GitHubContributorRemoval,
    GitHubContributors,
    GitHubInvitationRequest,
    GitHubInvitationResult,
    GitHubJoinRequest,
    GitHubJoinResult,
    GitHubProjectSharing,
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

    @contract.route("GET", "/projects/{project_id}/github", core=False, responses={
        403: {"model": ErrorResponse, "description": "GitHub doesn't let the account do this"},
        404: {"model": ErrorResponse, "description": "No such project, or GitHub doesn't show the account what was asked for"},
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub"},
        502: {"model": ErrorResponse, "description": "GitHub gave an unexpected answer"},
        503: {"model": ErrorResponse, "description": "GitHub or the device's keyring can't be used now"},
    })
    def get_project_github_sharing(project_id: Annotated[str, Path()]) -> GitHubProjectSharing:
        """Read how a project can be shared over GitHub"""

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
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub, or it is a Home"},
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
        409: {"model": ErrorResponse, "description": "Not signed in to GitHub, or the project isn't on GitHub, or it is a Home"},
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
