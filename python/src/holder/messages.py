"""Holder Messages: the .holder files one Holder sends another."""

from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING, Literal

from .generated.api.default import post_messages_device_request, post_messages_read
from .generated.models import DeviceRequest as _DeviceRequest
from .generated.models import DeviceRequestMessageRequest, HolderMessageRead
from .generated.types import UNSET, Unset

if TYPE_CHECKING:
    from .client import Holder
    from .models.project import Project


@dataclass(frozen=True, slots=True)
class DeviceRequest:
    """A device asking to be added to a project's repository with its own SSH key."""

    public_key: str
    device_name: str | None = None
    repository: str | None = None


@dataclass(frozen=True, slots=True)
class MessageSummary:
    """What a Holder Message is, read without acting on it."""

    id: str
    type: Literal["recovery.key", "device.request"]
    created_at: int
    project_id: str | None
    project_name: str | None
    from_device: str | None
    device_request: DeviceRequest | None


@dataclass(frozen=True, slots=True)
class MessageFile:
    """A Holder Message written for sending: save [text] as [file_name]."""

    id: str
    text: str
    file_name: str


def _value[T](value: T | Unset) -> T | None:
    return None if isinstance(value, Unset) else value


class Messages:
    """Read and write Holder Messages (.holder files).

    A recovery key message comes from ``project.export_recovery_token()`` and goes back in through
    ``holder.projects.recover()``; reading one here says what it is without opening it.
    """

    def __init__(self, holder: Holder) -> None:
        self._holder = holder

    def read(self, text: str) -> MessageSummary:
        """Say what a message is, without acting on it.

        A file that isn't a message this Holder can read raises the daemon's InvalidArgument error,
        whose message says why.
        """
        if not isinstance(text, str) or not text:
            raise ValueError("text must be a nonempty string")
        data = self._holder._call(post_messages_read, body=HolderMessageRead(message=text))
        request = _value(data.device_request)
        return MessageSummary(
            id=data.id,
            type=data.type_.value,
            created_at=data.created_at,
            project_id=_value(data.project_id),
            project_name=_value(data.project_name),
            from_device=_value(data.from_device),
            device_request=None if request is None else DeviceRequest(
                public_key=request.public_key,
                device_name=_value(request.device_name),
                repository=_value(request.repository),
            ),
        )

    def device_request(
        self,
        public_key: str,
        *,
        device_name: str | None = None,
        repository: str | None = None,
        project: Project | None = None,
    ) -> MessageFile:
        """Write a device's request to be added to a repository, for its owner's Holder to open.

        The key must be a complete OpenSSH public key; its comment is dropped.
        """
        if not isinstance(public_key, str) or not public_key:
            raise ValueError("public_key must be a nonempty string")
        body = DeviceRequestMessageRequest(
            request=_DeviceRequest(
                public_key=public_key,
                device_name=UNSET if device_name is None else device_name,
                repository=UNSET if repository is None else repository,
            ),
            project_id=UNSET if project is None else project.id,
            project_name=UNSET if project is None else project.name,
        )
        data = self._holder._call(post_messages_device_request, body=body)
        return MessageFile(id=data.id, text=data.message, file_name=data.file_name)
