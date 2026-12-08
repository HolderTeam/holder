"""Holder Messages: one file format (.holder) for anything one Holder sends to another.

A message is a small JSON envelope: format, version, id, type, when it was made, who it's from,
which project it's about, what it replies to, and the type's payload. The person delivers it
however they like. Opening one never acts on its own: it says what the message is, and a person
decides.
"""

from typing import Annotated, Literal

from authoring import MISSING, Field, Record, Timestamp

from ..projects.ids import ProjectId

type HolderMessageType = Literal["recovery.key", "device.request"]
"""What a message is: a project's recovery key, or a device asking to be added to a repository."""

type HolderMessageText = Annotated[str, Field(min_length=1)]
"""A Holder Message as its file holds it."""


class HolderMessageRead(Record):
    """A message to read."""

    message: HolderMessageText
    """The message as its file holds it."""


class DeviceRequest(Record):
    """A device asking to be added to a project's repository with its own SSH key."""

    public_key: Annotated[str, Field(min_length=1)]
    """The device's OpenSSH public key line, without a comment."""
    device_name: str | MISSING = MISSING
    """The device's name, as its owner would know it."""
    repository: str | MISSING = MISSING
    """The repository as owner/repo, when the device knows it."""


class DeviceRequestMessageRequest(Record):
    """A device request to write as a message."""

    request: DeviceRequest
    """What the device asks."""
    project_id: ProjectId | MISSING = MISSING
    """The project the request is about."""
    project_name: str | MISSING = MISSING
    """The project's name, shown to whoever opens the message."""


class HolderMessageFile(Record):
    """A message written for sending."""

    id: str
    """The message's ID."""
    message: str
    """The message as its file holds it."""
    file_name: str
    """A name for its file, ending .holder."""


class HolderMessageSummary(Record):
    """What a message is, read without acting on it. A recovery key's payload stays sealed: importing it takes its
    password."""

    id: str
    """The message's ID."""
    type: HolderMessageType
    """What the message is."""
    created_at: Timestamp
    """When the message was made, as its sender's clock had it."""
    project_id: ProjectId | MISSING = MISSING
    """The project the message is about. A recovery key names none: its project stays inside its encryption."""
    project_name: str | MISSING = MISSING
    """That project's name, as the sender named it; absent for a recovery key."""
    from_device: str | MISSING = MISSING
    """The device that sent it, as the sender named it."""
    device_request: DeviceRequest | MISSING = MISSING
    """For a device request, what the device asks."""
