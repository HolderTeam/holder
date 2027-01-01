"""Adding one of the person's devices to Home: from the device that has it, and on the new one."""

from typing import Literal

from authoring import Int64, Record

from ..projects.models import Project

type HomeInvitationStatus = Literal[
    "starting", "waiting_for_device", "waiting_for_number", "sending", "sent",
    "cancelled", "expired", "wrong_numbers", "two_devices", "failed",
]
"""How adding a device stands: there's no code yet; a code is there to scan; a device has asked, and shows the number
to type here; the number is being checked and what opens Home sent; or that device has it. The others end it without
giving a device anything: cancelled here, too late, too many wrong numbers, two devices with the same code, or
failed."""


class HomeToJoin(Record):
    """Where a code would have a device join a Home. Show it on both devices, for the person to compare. That helps
    against a mistake, not against somebody else's code, which can say anything."""

    address: str
    """Home's Git address."""
    server: str
    """The server in that address, with any port. Show it by itself: the rest can be made to look like another's."""
    account: str | None
    """Whose it is on GitHub; null for another server."""
    computer: str | None
    """What the device that shows the code calls itself; null when it hasn't said."""
    home_code: str | None
    """The end of Home's ID, in groups of four; null when the code doesn't say."""


class HomeInvitation(Record):
    """An attempt to add a device to Home."""

    invitation_id: str
    """The attempt's ID."""
    status: HomeInvitationStatus
    """How it stands."""
    code: str | None
    """What the QR code says; null before there is one, and once it can't be used. Whoever has it can ask to join."""
    home: HomeToJoin | None
    """What the code says of Home; null before there is a code."""
    device_name: str | None
    """What the device that asked calls itself, which can be anything; null when it hasn't said."""
    wrong_number: bool
    """Whether the last number typed was wrong."""
    expires_at: Int64 | None
    """When the code stops working, in seconds since the Unix epoch; null before there is one."""
    message: str | None
    """What failed, or what is in the way while Holder keeps trying; null otherwise."""


class HomeInvitationNumber(Record):
    """The number the new device shows."""

    number: str
    """Its six digits, and nothing else."""


class HomeDevice(Record):
    """A device that uses the person's Home."""

    device_id: str
    """Its ID in Home."""
    name: str
    """What it calls itself. It can be empty."""
    added_at: Int64
    """When it was added, in seconds since the Unix epoch."""
    joined_at: Int64 | None
    """When it first had Home's cards; null for one that never finished, which may still be able to open Home."""
    ssh_key: str | None
    """The fingerprint of its own SSH key, as in SHA256:…, to find it by on a Git server; null when it has none."""
    this_device: bool
    """Whether it's the one asked."""


class HomeJoinProgress(Record):
    """How joining a Home stands. Without a number, the other device hasn't answered yet."""

    number: str | None
    """Six digits to show, for the person to type on the other device; null until it has answered."""
    needs_confirming: bool
    """The number was typed, but this device has cards or projects of its own, which would go to that Home. So ask the
    person whether their other device says that this one can open Home now. A code from somebody else can look right in every
    other way. Nothing is here yet, and stopping leaves it so."""
    project: Project | None
    """Home, once the number was typed, and confirmed if needed. Its cards come with its first sync."""
