"""Sharing a project over GitHub. The daemon does it, so that every client on a device shares one sign-in.

Git sync uses none of this: a project on another host, or one shared by hand, works without it.
"""

from typing import Literal

from authoring import Int64, Record

from ..messages.device_requests import DeviceKeyOwner

type GitHubSignInStatus = Literal["pending", "connected", "cancelled", "declined", "expired", "failed"]
"""How a sign-in stands: waiting for the person to enter the code; done; cancelled here; refused by them on GitHub;
too late, so a new code is needed; or failed."""

type GitHubRepositoryAccess = Literal["admin", "write", "read", "not_visible", "unknown"]
"""What the signed-in account can do on a repository. Only an admin can manage who shares it. A repository is
not_visible when Holder's GitHub App isn't installed on it, or the account can't see it."""

type GitHubProblem = Literal[
    "github_sign_in_required", "github_forbidden", "github_not_found", "github_rate_limited", "github_offline",
    "github_error", "keyring_unavailable",
]
"""What went wrong with GitHub, by the code a failed request gives."""

type GitHubInvitationOutcome = Literal[
    "invited", "already_invited", "already_contributor", "granted_push", "no_such_account",
]
"""What inviting someone did: sent an invitation; nothing, as one is waiting for them; nothing, as they can push
already; let them push at once, as they already had access; or nothing, as GitHub has no such account."""

type GitHubCancellationOutcome = Literal["cancelled", "accepted_first", "still_there", "unconfirmed"]
"""What cancelling an invitation did: it's gone; it had been accepted, so they are a contributor; GitHub still lists
it; or GitHub was asked, but whether it's gone couldn't be read."""

type GitHubRemovalOutcome = Literal[
    "removed", "is_owner", "is_yourself", "still_there", "access_elsewhere", "unconfirmed",
]
"""What removing someone did. is_owner and is_yourself change nothing. still_there: GitHub was asked, but still lists
them. access_elsewhere: they were removed, but can still push through an organization, so keep their devices.
unconfirmed: GitHub was asked, but whether they are gone couldn't be read, so their devices were left."""

type GitHubDeviceOutcome = Literal["removed", "not_forgotten", "still_there", "unsure"]
"""What became of a device that synced with a key of its own: it can't any more; the same, but the project still lists
it, and removing its person again finishes that; it can still sync, as GitHub didn't delete its key; or the project
lists it as theirs but its key on GitHub doesn't say so, so it was left for the owner to look at."""

type GitHubJoinOutcome = Literal["joined", "already_in", "read_only", "invitation_expired", "not_invited"]
"""What joining did: accepted the invitation; nothing, as the account can push already; or nothing, as it can only
read the repository, its invitation can't be accepted any more, or it has none and can't see the repository."""

type GitHubSetupOutcome = Literal[
    "ready", "app_needed", "permissions_needed", "repository_public"
]
"""What setting up a project's repository did: it's there, private, and is the project's remote now; nothing, as the
account's owner has to allow Holder's GitHub App on it first; nothing, as they have to accept a permission that the App
asks for since they allowed it; or nothing, as a repository made for the project earlier has become public since."""

class GitHubAccount(Record):
    """A GitHub account."""

    account_id: Int64
    """Its numeric ID, which never changes."""
    login: str
    """Its username, which can."""


class GitHubAccountStatus(Record):
    """This device's GitHub sign-in."""

    account: GitHubAccount | None
    """Who is signed in; null for nobody."""
    needs_sign_in: bool
    """Whether GitHub no longer accepts the sign-in, so the person has to sign in again. Known once something has
    asked GitHub since."""


class GitHubSignIn(Record):
    """An attempt to sign in with a code the person types on github.com, on any device."""

    attempt_id: str
    """The attempt's ID."""
    status: GitHubSignInStatus
    """How it stands."""
    user_code: str | None
    """The code to type; null once the attempt is over."""
    verification_url: str
    """Where to type it."""
    expires_at: Int64
    """When the code stops working, in seconds since the Unix epoch."""
    message: str | None
    """Why it ended without signing in, for the person; null otherwise."""


class GitHubProjectSharing(Record):
    """How a project can be shared over GitHub from this device."""

    repository: str | None
    """Its repository on GitHub, as owner/repo; null when its remote isn't on GitHub, or it has none."""
    access: GitHubRepositoryAccess | None
    """What the signed-in account can do there; null with repository, or when nobody is signed in."""


class GitHubContributor(Record):
    """Someone who can work on a project's repository."""

    account_id: Int64
    """Their account's ID."""
    login: str
    """Their username now."""
    owner: bool
    """Whether they own the repository, so can't be removed."""
    can_push: bool | None
    """Whether GitHub reports push permission, or null when the listing omits it."""


class GitHubInvitation(Record):
    """An invitation that hasn't been accepted."""

    invitation_id: Int64
    """Its ID."""
    login: str
    """Who was invited."""
    expired: bool
    """Whether it can't be accepted any more. Inviting them again replaces it."""
    account_id: Int64 | None
    """The invitee's stable account ID when GitHub supplies it, distinct from the invitation ID."""


class GitHubContributors(Record):
    """Who can work on a project's repository."""

    repository: str
    """The GitHub repository checked for this response, as owner/repo."""
    members: list[GitHubContributor]
    """The repository's own collaborators, the owner first. Not those with access through an organization."""
    invitations: list[GitHubInvitation]
    """Invitations not accepted yet."""
    devices: list[DeviceKeyOwner]
    """Current repository deploy keys titled by Holder for a particular GitHub account.
    This records an approval. It does not show whether the device has synced."""
    devices_still_syncing: list[DeviceKeyOwner]
    """Devices with keys of their own, which can still sync although their person can't push any more. Removing that
    person stops them."""
    still_listed: list[GitHubAccount]
    """People who have no access any more, but whose devices the project itself still lists. Removing them again
    finishes that."""


class GitHubJoinResult(Record):
    """What joining a project shared with the signed-in account did."""

    outcome: GitHubJoinOutcome
    """What happened. The project can sync after joined and already_in."""


class GitHubSetupResult(Record):
    """What setting up a project's repository did."""

    outcome: GitHubSetupOutcome
    """What happened. The project can sync once it's ready."""
    repository: str | None
    """The repository, as owner/repo; null before there is one."""
    url: str | None
    """The page on GitHub where it can be put right; null when it's ready."""


class GitHubInvitationRequest(Record):
    """Someone to invite."""

    login: str
    """Their GitHub username."""


class GitHubInvitationResult(Record):
    """What inviting someone did."""

    outcome: GitHubInvitationOutcome
    """What happened."""
    invitation_id: Int64 | None
    """The invitation waiting for them, for the project's file; null when there's none, or GitHub didn't say."""


class GitHubShareFileRequest(Record):
    """A project's file to make for someone."""

    pin: str
    """The password for an encrypted project's file. Ignored, and may be empty, for a plain project."""
    invitation_id: Int64 | None
    """The invitation waiting for them, so that their Holder can accept it; null for none."""


class GitHubShareFile(Record):
    """A project's file, to send to someone."""

    file: str
    """A Holder Message (.holder) of type recovery.key."""


class GitHubJoinRequest(Record):
    """How to join a project."""

    file: str | None
    """The file the project came in, which names the invitation to accept: GitHub doesn't list invitations to Holder.
    Null when there's none to hand."""


class GitHubCancellationResult(Record):
    """What cancelling an invitation did."""

    outcome: GitHubCancellationOutcome
    """What happened."""


class GitHubDeviceRemoval(Record):
    """What became of a device whose access was to be removed."""

    deploy_key_id: Int64
    """Its key's ID on GitHub."""
    outcome: GitHubDeviceOutcome
    """What became of it."""


class GitHubContributorRemoval(Record):
    """What removing someone did."""

    outcome: GitHubRemovalOutcome
    """What became of their access."""
    account_gone: bool
    """Whether their account no longer exists, so there were only devices to remove."""
    devices: list[GitHubDeviceRemoval]
    """What became of each of their devices."""
    records_unread: bool
    """Whether the project's own list of devices couldn't be read, so a device only it names may have been missed."""
    problem: GitHubProblem | None
    """What went wrong, when it's unconfirmed or not every device could be checked or removed. Removing them again
    finishes it."""
