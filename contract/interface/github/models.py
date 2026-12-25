"""Sharing a project over GitHub. The daemon does it, so that every client on a device shares one sign-in.

Git sync uses none of this: a project on another host, or one shared by hand, works without it.
"""

from typing import Annotated, Literal

from pydantic import Field

from authoring import Int32, Int64, Record

from ..messages.device_requests import DeviceKeyOwner, DeviceRequestDecision
from ..messages.models import DeviceRequest

type GitHubSignInStatus = Literal["pending", "connected", "cancelled", "declined", "expired", "failed"]
"""How a sign-in stands: waiting for the person to enter the code; done; cancelled here; refused by them on GitHub;
too late, so a new code is needed; or failed."""

type GitHubRepositoryAccess = Literal["admin", "write", "read", "not_visible", "unknown"]
"""What the signed-in account can do on a repository. Only an admin can manage who shares it. A repository is
not_visible when Holder's GitHub App isn't installed on it, or the account can't see it."""

type GitHubProblem = Literal[
    "github_sign_in_required", "github_forbidden", "github_not_found", "github_rate_limited", "github_offline",
    "github_key_in_use", "github_error", "keyring_unavailable",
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

type GitHubDeviceOutcome = Literal["removed", "not_forgotten", "still_there", "gone", "kept", "unsure"]
"""What became of a device: it can't sync any more; the same, but the project still lists it, and removing it again
finishes that; it can still sync, as GitHub didn't delete its key; its key was already gone; it was kept, as its
person can push again or its key names nobody; or the project lists it as theirs but its key on GitHub doesn't say so,
so it was left for the owner to look at."""

type GitHubApprovalOutcome = Literal["added", "not_added", "key_conflict", "added_not_recorded", "added_not_closed"]
"""What approving a device did. key_conflict: its key is already on the repository, but read-only or for someone else.
added_not_recorded and added_not_closed: it can sync, but the project doesn't list it, or its request is still open;
approving it again finishes that."""

type GitHubDeviceAccessStatus = Literal["not_asked", "waiting", "added", "declined", "accepted"]
"""How this device's request to join a repository stands. added: it was closed as done, which only a sync proves.
accepted: GitHub has known this device's key since it asked, so if it's refused now, it was removed."""

type GitHubJoinOutcome = Literal["joined", "already_in", "read_only", "invitation_expired", "not_invited"]
"""What joining did: accepted the invitation; nothing, as the account can push already; or nothing, as it can only
read the repository, its invitation can't be accepted any more, or it has none and can't see the repository."""

type GitHubSetupOutcome = Literal["ready", "app_needed", "repository_public"]
"""What setting up a project's repository did: it's there, private, and is the project's remote now; nothing, as the
account's owner has to allow Holder's GitHub App on it first; or nothing, as a repository made for the project earlier
has become public since."""

type GitHubDeclineOutcome = Literal["declined", "not_open", "has_access"]
"""What declining a request did: closed it; nothing, as it was dealt with since; or nothing, as the device's key is on
the repository, so the device has to be removed first."""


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
    automatic_approval: bool
    """Whether this device adds the devices of people who can push without asking. Off until it's turned on."""


class GitHubAutomaticApproval(Record):
    """Whether this device adds devices to a project's repository without asking."""

    enabled: bool
    """Whether it does. Requests that were edited, or whose key was added by hand, still wait for the owner."""


class GitHubContributor(Record):
    """Someone who can work on a project's repository."""

    account_id: Int64
    """Their account's ID."""
    login: str
    """Their username now."""
    owner: bool
    """Whether they own the repository, so can't be removed."""


class GitHubInvitation(Record):
    """An invitation that hasn't been accepted."""

    invitation_id: Int64
    """Its ID."""
    login: str
    """Who was invited."""
    expired: bool
    """Whether it can't be accepted any more. Inviting them again replaces it."""


class GitHubContributors(Record):
    """Who can work on a project's repository."""

    members: list[GitHubContributor]
    """The repository's own collaborators, the owner first. Not those with access through an organization."""
    invitations: list[GitHubInvitation]
    """Invitations not accepted yet."""
    devices_still_syncing: list[DeviceKeyOwner]
    """Devices that can still sync although their person can't push any more."""


class GitHubDevice(Record):
    """A device Holder added to a project's repository."""

    deploy_key_id: Int64
    """Its key's ID on GitHub."""
    title: str | None
    """Its key's title on GitHub; null when the key is gone, so the device can't sync."""
    key_fingerprint: str | None
    """Its key's fingerprint, to compare with the one on the device: GitHub's key when it has one."""
    login: str | None
    """Whose it is, by their username when it was added; null when the key doesn't say."""
    device_name: str | None
    """The device's name; null when its request gave none."""
    added_at: Int64 | None
    """When it was added, in seconds since the Unix epoch; null when the project has no record of it."""


class GitHubDevices(Record):
    """The devices Holder added to a project's repository."""

    devices: list[GitHubDevice]
    """Those that can sync, then those that only the project still lists. Not keys added by hand."""
    records_unread: bool
    """Whether the project's own list of devices couldn't be read, so one that only it names may be missing."""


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


class GitHubPendingRequest(Record):
    """A device waiting for the owner to add it."""

    project_id: str
    """The project it asks to join."""
    repository: str
    """The project's repository."""
    issue_number: Int32
    """The number of the issue that carries the request."""
    author: GitHubAccount
    """Who asked."""
    request: DeviceRequest | None
    """What they asked; null when the issue doesn't hold one complete request, so it can only be declined."""
    key_fingerprint: str | None
    """The device's key as SHA256:..., to compare with the device; null with request."""
    has_access: bool
    """Whether the device can sync already. Approving it finishes adding it; it can't be declined."""


class GitHubAddedDevice(Record):
    """A device this daemon added without asking."""

    project_id: str
    """The project it joined."""
    repository: str
    """The project's repository."""
    issue_number: Int32
    """The number of the issue that carried the request."""
    login: str
    """Whose device it is."""
    device_name: str | None
    """The device's name; null when it gave none."""
    added_at: Int64
    """When it was added, in seconds since the Unix epoch."""


class GitHubRemovedDevice(Record):
    """A device this daemon removed because its person can't push any more."""

    project_id: str
    """The project it was removed from."""
    repository: str
    """The project's repository."""
    login: str | None
    """Whose device it was; null when its key didn't say."""
    device_name: str | None
    """The device's name; null when it gave none."""
    removed_at: Int64
    """When it was removed, in seconds since the Unix epoch."""


class GitHubHiddenRepository(Record):
    """A repository GitHub doesn't show the signed-in account, so its requests can't be found.

    If it's theirs, Holder's GitHub App isn't installed on it.
    """

    project_id: str
    """The project."""
    repository: str
    """The project's repository."""


class GitHubDeviceRequests(Record):
    """Devices asking to join the projects the signed-in account administers, as last checked."""

    pending: list[GitHubPendingRequest]
    """Those waiting for the owner."""
    added: list[GitHubAddedDevice]
    """Those added without asking since the daemon started, the latest last."""
    removed: list[GitHubRemovedDevice]
    """Those removed since the daemon started, the latest last."""
    hidden: list[GitHubHiddenRepository]
    """Repositories whose requests can't be found."""
    checked_at: Int64 | None
    """When every repository was last checked, in seconds since the Unix epoch; null for not yet."""
    problem: GitHubProblem | None
    """Why the latest check couldn't finish; null when it did."""


class GitHubDeviceApproval(Record):
    """A request to approve, as the owner was shown it. It isn't added if it has changed since."""

    author_id: Int64
    """The ID of the account that asked."""
    request: DeviceRequest
    """What it asked."""


class GitHubDeviceApprovalResult(Record):
    """What approving a device did."""

    outcome: GitHubApprovalOutcome
    """What happened."""
    decision: DeviceRequestDecision
    """What the request's check decided. Anything but approve is why it wasn't added."""
    login: str | None
    """The requester's username now; null when their account is gone."""
    message: str | None
    """What stopped an approval that was only partly done; null otherwise."""


class GitHubSentRequestText(Record):
    """What someone sent to ask for their device to be added."""

    text: Annotated[str, Field(min_length=1, max_length=65536)]
    """A Holder Message, the request as text, or only the device's public key."""


class GitHubSentRequest(Record):
    """A device request that was sent by hand, for the owner to look at."""

    request: DeviceRequest
    """What it asks."""
    key_fingerprint: str
    """Its key's fingerprint, to compare with the one on the device."""


class GitHubSentDevice(Record):
    """A device to add from a request that was sent by hand."""

    request: DeviceRequest
    """What it asked, as the owner was shown it."""
    account_id: Int64 | None
    """The contributor whose device it is, so that removing them removes it too; null when it's nobody's on GitHub."""


class GitHubDeviceDecline(Record):
    """A request to decline."""

    request: DeviceRequest | None
    """What it asked, as the owner was shown it; null when it couldn't be read."""


class GitHubDeviceDeclineResult(Record):
    """What declining a request did."""

    outcome: GitHubDeclineOutcome
    """What happened."""


class GitHubDeviceAccess(Record):
    """This device's own request to join a project's repository."""

    status: GitHubDeviceAccessStatus
    """How it stands."""
    issue_number: Int32 | None
    """Its issue on GitHub; null when it hasn't asked."""
    key_fingerprint: str | None
    """The fingerprint of this device's key for the repository, for its owner to compare; null when it has none yet."""


class GitHubDeviceAccessMessage(Record):
    """This device's request, to send to the repository's owner by hand."""

    file_name: str
    """A name for its file, ending .holder."""
    message: str
    """The request as a Holder Message, for a file."""
    text: str
    """The request as text, to paste."""
