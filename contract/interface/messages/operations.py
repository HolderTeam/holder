"""Message operations."""

from typing import Annotated

from fastapi import Body

from authoring import Contract

from .models import DeviceRequestMessageRequest, HolderMessageFile, HolderMessageRead, HolderMessageSummary


def register(contract: Contract) -> None:
    @contract.route("POST", "/messages/read")
    def read_holder_message(request: Annotated[HolderMessageRead, Body()]) -> HolderMessageSummary:
        """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big, or has
        a format version or type this Holder doesn't know is InvalidArgument."""

    @contract.route("POST", "/messages/device-request")
    def write_device_request_message(request: Annotated[DeviceRequestMessageRequest, Body()]) -> HolderMessageFile:
        """Write a device request as a Holder Message for its sender to deliver. A public key that isn't a complete
        OpenSSH key is InvalidArgument; its comment is dropped."""
