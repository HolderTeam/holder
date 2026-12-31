"""Adding one of the person's devices to Home, from the device that has it."""

from typing import Literal

from authoring import Int64, Record

type HomeInvitationStatus = Literal[
    "starting", "waiting_for_device", "waiting_for_number", "sending", "sent",
    "cancelled", "expired", "wrong_numbers", "two_devices", "failed",
]
"""How adding a device stands: there's no code yet; a code is there to scan; a device has asked, and shows the number
to type here; the number is being checked and what opens Home sent; or that device has it. The others end it without
giving a device anything: cancelled here, too late, too many wrong numbers, two devices with the same code, or
failed."""


class HomeInvitation(Record):
    """An attempt to add a device to Home."""

    invitation_id: str
    """The attempt's ID."""
    status: HomeInvitationStatus
    """How it stands."""
    code: str | None
    """What the QR code says; null before there is one, and once it can't be used. Whoever has it can ask to join."""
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
