"""Message operations."""

from typing import Annotated

from fastapi import Body

from authoring import Contract

from .device_requests import (
    DeviceKeyDescription,
    DeviceKeyDescriptionRequest,
    DeviceKeyOwner,
    DeviceRequestCheck,
    DeviceRequestIssueText,
    DeviceRequestReading,
    DeviceRequestText,
    DeviceRequestVerdict,
    LeftoverDeviceKeySearch,
    PushPermission,
    RepositoryDeviceKeys,
)
from .models import (
    DeviceRequest,
    DeviceRequestMessageRequest,
    HolderMessageFile,
    HolderMessageRead,
    HolderMessageSummary,
)


def register(contract: Contract) -> None:
    @contract.route("POST", "/messages/read")
    def read_holder_message(request: Annotated[HolderMessageRead, Body()]) -> HolderMessageSummary:
        """Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too big, or has
        a format version or type this Holder doesn't know is InvalidArgument."""

    @contract.route("POST", "/messages/device-request")
    def write_device_request_message(request: Annotated[DeviceRequestMessageRequest, Body()]) -> HolderMessageFile:
        """Write a device request as a Holder Message for its sender to deliver. A public key that isn't a complete
        OpenSSH key is InvalidArgument; its comment is dropped."""

    @contract.runtime_operation(context="none")
    def read_device_request_text(request: DeviceRequestText) -> DeviceRequestReading:
        """Find the device request in a text, such as an issue's body or a pasted message.

        A bare public key is a request without details. Quoting and line wrapping by a mail client are undone, and a
        key's comment is dropped. Only a complete key counts, and every key in the text must be the same one, so the
        details can only belong to it.
        """

    @contract.runtime_operation(context="none")
    def write_device_request_issue(request: DeviceRequest) -> DeviceRequestIssueText:
        """Write a device request as text, and as an issue for the repository's owner to find.

        read_device_request_text reads either back. A key that isn't complete, a repository that isn't owner/repo or a
        name that is too long is InvalidArgument.
        """

    @contract.runtime_operation(context="none")
    def check_device_request(check: DeviceRequestCheck) -> DeviceRequestVerdict:
        """Decide whether a device that asked through an issue may be added.

        The issue must still be the request the owner was shown: open, labelled, from the same account and asking for
        the same thing, for this repository. Its author must be able to push now. An automatic decision also needs the
        issue never to have been edited. Anything unconfirmed is never approved.
        """

    @contract.runtime_operation(context="none")
    def read_push_permission(permission: str) -> PushPermission:
        """Whether a collaborator's permission, as GitHub names it (admin, write, read or none), lets them push."""

    @contract.runtime_operation(context="none")
    def describe_device_key(request: DeviceKeyDescriptionRequest) -> DeviceKeyDescription:
        """Give the title to add a device's key under, and its fingerprint."""

    @contract.runtime_operation(context="none")
    def read_device_key_owners(request: RepositoryDeviceKeys) -> list[DeviceKeyOwner]:
        """Say whose device each of a repository's deploy keys is for, in the order given.

        Only the end of a title that describe_device_key wrote counts: the device's name before it is the requester's.
        """

    @contract.runtime_operation(context="none")
    def find_leftover_device_keys(request: LeftoverDeviceKeySearch) -> list[DeviceKeyOwner]:
        """Find the keys Holder added for accounts that are not among a repository's direct collaborators.

        These are only candidates: an organization's team can give access too, so check each account's permission before
        removing its key. Keys added by hand are left out.
        """
