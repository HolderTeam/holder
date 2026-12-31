"""Operations for adding a device to Home, all served by the daemon alone."""

from typing import Annotated

from fastapi import Body, Path

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import HomeInvitation, HomeInvitationNumber


def register(contract: Contract) -> None:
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
