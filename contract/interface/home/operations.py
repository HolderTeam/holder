"""Operations for adding a device to Home: the daemon serves those of the device with Home, and core has the others."""

from typing import Annotated

from fastapi import Body, Path

from authoring import Contract, Field
from authoring.routes import ErrorResponse

from ..errors import AccessDenied, Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from .models import HomeDevice, HomeInvitation, HomeInvitationNumber, HomeJoinProgress, HomeToJoin


def register(contract: Contract) -> None:
    @contract.route("GET", "/home/devices", errors=[KeyringUnavailable, KeyMissing, DataCorrupted])
    def list_home_devices() -> list[HomeDevice]:
        """List the devices that use the person's Home, oldest first.

        Each lists itself when Home syncs, so there are none before that, or without a Home. Those that were taken off
        the list aren't here.
        """

    @contract.route("DELETE", "/home/devices/{device_id}",
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def remove_home_device(device_id: Annotated[str, Path(min_length=1)]) -> list[HomeDevice]:
        """Take a device off the list, on all of the person's devices once Home has synced. Returns those that are left.

        That doesn't lock it out, and it keeps what it has. To keep a lost one from getting more, the person has to block
        it on the Git server. The device this is asked on is a Conflict.
        """

    @contract.route("POST", "/home/devices/{device_id}/restore",
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def restore_home_device(device_id: Annotated[str, Path(min_length=1)]) -> list[HomeDevice]:
        """Put a device back on the list, when it was taken off by mistake. Returns the whole list."""

    @contract.core_operation(errors=[])
    def name_this_device(name: str, ssh_key: str | None) -> None:
        """Say what this device calls itself, for the list of devices in Home.

        Call it whenever the app starts. Core then lists the device at Home's next sync. ssh_key is the fingerprint of
        the device's own SSH key, if it has one.
        """

    @contract.route("POST", "/home/invitations", core=False, responses={
        503: {"model": ErrorResponse, "description": "Adding a device isn't turned on"},
    })
    def start_home_invitation() -> HomeInvitation:
        """Start adding a device to Home

        Not ready to use: it is turned off unless the daemon is told otherwise. The daemon makes a code for the new
        device to scan, and waits for it; read the attempt to follow it. One still going on is returned as it is.
        """

    @contract.route("GET", "/home/invitations/{invitation_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "It isn't the latest attempt"},
        503: {"model": ErrorResponse, "description": "Adding a device isn't turned on"},
    })
    def get_home_invitation(invitation_id: Annotated[str, Path()]) -> HomeInvitation:
        """Read how adding a device stands"""

    @contract.route("POST", "/home/invitations/{invitation_id}/number", core=False, responses={
        404: {"model": ErrorResponse, "description": "It isn't the latest attempt"},
        409: {"model": ErrorResponse, "description": "It isn't waiting for a number"},
        503: {"model": ErrorResponse, "description": "Adding a device isn't turned on"},
    })
    def type_home_invitation_number(
        invitation_id: Annotated[str, Path()], request: Annotated[HomeInvitationNumber, Body()],
    ) -> HomeInvitation:
        """Give the number that the new device shows

        Read the attempt for the result. The right one lists the device in Home and sends it what opens Home. A few
        wrong ones end the attempt.
        """

    @contract.route("DELETE", "/home/invitations/{invitation_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "It isn't the latest attempt"},
        503: {"model": ErrorResponse, "description": "Adding a device isn't turned on"},
    })
    def cancel_home_invitation(invitation_id: Annotated[str, Path()]) -> HomeInvitation:
        """Stop adding a device

        One that is over already is returned as it is, and so is one still sending, which ends by itself.
        """

    @contract.core_operation(errors=[Conflict, KeyringUnavailable])
    def read_home_code(code: Annotated[str, Field(min_length=1)]) -> HomeToJoin:
        """Read where a code scanned from another device leads, without the network.

        Ask the person whether that is their own Home before joining it: what is on this device would move into it. A
        Conflict if this device already has this Home. Its own may sync somewhere else: use_project_as_home says what
        happens to it then. What isn't one of these codes is InvalidArgument.
        """

    @contract.core_operation(errors=[AccessDenied, Conflict, KeyringUnavailable])
    def ask_to_join_home(code: Annotated[str, Field(min_length=1)], device_name: str) -> None:
        """Ask the device that showed the code to let this one join, and wait for the network.

        Not ready to use: the fixes for its security review haven't been checked yet. After an error, asking again with the same code is
        safe. A new code ends the earlier attempt. The attempt is this context's, and goes with it. A Git server that
        shows another key than the code has is a Conflict. AccessDenied means that the server is the right one, but the
        person has to let this device in there first.
        """

    @contract.core_operation(errors=[Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def check_joining_home(confirmed: bool) -> HomeJoinProgress:
        """Look for the other device's answer, and wait for the network. Call it every few seconds.

        confirmed is whether the person has said that their other device says this one can open Home now. Pass false until the
        progress has needs_confirming.

        Once it returns the project, the attempt is over: sync that project, then call use_project_as_home. If the app
        is stopped in between, ensure_home_project does the last step when the cards are here. A Conflict when this
        context isn't joining a Home, when somebody else answered the code too, or when what came isn't a Home this
        device can take: it never replaces a key that is here.
        """

    @contract.core_operation(errors=[])
    def stop_joining_home() -> None:
        """Forget the attempt to join a Home, if there is one. The other device's code stays until it's closed."""
