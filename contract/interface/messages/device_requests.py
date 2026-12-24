"""Device requests as text and as issues on a Git host, and the rules for approving them.

Every Holder follows these, so a request made on one platform is read, checked and approved the same way on another.
None of them talks to the host: the caller fetches what it says and passes it in.
"""

from typing import Annotated, Literal

from authoring import MISSING, Field, Int64, Record

from .models import DeviceRequest

type DeviceRequestReadingStatus = Literal["found", "no_key", "ambiguous", "incomplete", "invalid_details"]
"""What a text holds: one complete request; no complete key; several requests, so which details go with the key is
unclear; a cut-off or damaged key beside a complete one; or a complete key with a repository that isn't owner/repo or
a device name that is too long."""

type DeviceRequestDecision = Literal["approve", "unreadable", "changed", "edited", "not_allowed", "unconfirmed"]
"""Whether to add a device: add it; its request isn't for this repository or isn't complete; its issue is no longer
the request the owner was shown; it was edited after it was filed, so the owner must decide; its author can't push to
the repository; or something the decision needs couldn't be confirmed."""


class DeviceRequestText(Record):
    """Text that may hold a device request, such as a pasted message."""

    text: str
    """The text."""


class DeviceRequestReading(Record):
    """What a text holds."""

    status: DeviceRequestReadingStatus
    """What was found."""
    request: DeviceRequest | MISSING = MISSING
    """The request, when status is found."""


class DeviceRequestIssueText(Record):
    """A device request written as text, and as the issue that carries it."""

    text: str
    """The request as plain text, for sending by hand."""
    title: str
    """The issue's title."""
    body: str
    """The issue's body: the text, and an ID of its own."""
    label: str
    """The label that marks the issue as a device request. It proves nothing about who made it."""


class DeviceRequestIssue(Record):
    """A device request's issue, as the Git host reports it now."""

    author_id: Annotated[Int64, Field(ge=1)]
    """The numeric ID of the account that filed it, which never changes."""
    open: bool
    """Whether it is open."""
    labels: list[str]
    """Its labels' names."""
    body: str
    """Its body."""


class DeviceRequestCheck(Record):
    """What a decision to add a device rests on."""

    repository: Annotated[str, Field(min_length=1)]
    """The repository the issue is on, as owner/repo."""
    shown_author_id: Annotated[Int64, Field(ge=1)]
    """The account that filed the request, as the owner was shown it."""
    shown_request: DeviceRequest
    """The request, as the owner was shown it."""
    issue: DeviceRequestIssue
    """The issue, fetched again for this decision."""
    automatic: bool
    """Whether the device would be added without the owner looking. An edited issue is then left for them."""
    edited: bool | None
    """Whether the issue was edited after it was filed; null when that couldn't be confirmed. Only an automatic
    decision uses it."""
    permission: str | None
    """The author's permission on the repository now, as the host names it; null when it couldn't be confirmed."""


class DeviceRequestVerdict(Record):
    """Whether to add a device."""

    decision: DeviceRequestDecision
    """The decision. Only approve means the device may be added."""


class PushPermission(Record):
    """What a collaborator's permission allows."""

    can_push: bool
    """Whether it lets them push."""


class GitHostAccount(Record):
    """An account on the Git host."""

    account_id: Annotated[Int64, Field(ge=1)]
    """Its numeric ID, which never changes."""
    login: Annotated[str, Field(min_length=1)]
    """Its login now."""


class DeviceKeyDescriptionRequest(Record):
    """A device's key to describe."""

    request: DeviceRequest
    """The device's request. Its own repository is not used."""
    repository: Annotated[str, Field(min_length=1)]
    """The repository the key is for, as owner/repo."""
    account: GitHostAccount | None
    """The account that asked, as the host reports it; null for a key that came without one, such as in a file."""


class DeviceKeyDescription(Record):
    """How a device's key is named on the Git host and recognised."""

    title: str
    """The deploy key's title. It ends with the account's login and ID when there is one: only the repository's
    admins can set a key's title, so that says whose device it is."""
    key_fingerprint: str
    """The key's fingerprint, SHA256:..., as ssh-keygen and GitHub show it."""


class RepositoryDeviceKey(Record):
    """A deploy key as the Git host lists it."""

    deploy_key_id: Annotated[Int64, Field(ge=1)]
    """Its ID on the host."""
    title: str
    """Its title."""


class RepositoryDeviceKeys(Record):
    """A repository's deploy keys."""

    keys: list[RepositoryDeviceKey]
    """The keys, as the host lists them."""


class LeftoverDeviceKeySearch(Record):
    """What a search for leftover keys compares."""

    keys: list[RepositoryDeviceKey]
    """The repository's deploy keys, as the host lists them."""
    members: list[GitHostAccount]
    """The repository's direct collaborators, with its owner. Only their IDs are compared, as logins can change."""


class DeviceKeyOwner(Record):
    """Whose device a deploy key is for, from its title."""

    deploy_key_id: Annotated[Int64, Field(ge=1)]
    """The key's ID on the host."""
    account_id: Int64 | None
    """The account Holder added it for; null for a key Holder didn't title for one, such as one added by hand."""
    login: str | None
    """That account's login when the key was added; null with account_id."""
    device_name: str | None
    """The device's name; null with account_id, or when its request gave none."""
