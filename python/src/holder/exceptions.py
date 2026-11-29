"""Errors raised by the high-level Holder API."""

from __future__ import annotations

from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from .models.card_reference import CardReferenceCandidate
    from .models.project import Project


class HolderError(Exception):
    """Base error for the high-level client."""


class ConnectionError(HolderError):
    """Daemon discovery, startup or transport failed."""


class DaemonUnavailableError(ConnectionError):
    """No local Holder daemon or discovery command could be found."""


class DaemonRequiredError(HolderError):
    """The requested operation requires a running Holder installation."""


class ClosedError(HolderError):
    """The client is outside its active context."""


class ProtocolError(HolderError):
    """The daemon returned an invalid or incompatible response."""


class APIError(HolderError):
    """A failed daemon request, with its status and error envelope."""

    def __init__(self, status: int, code: str, message: str) -> None:
        self.status = status
        self.code = code
        self.message = message
        super().__init__(f"{status} {code}: {message}")


class AuthenticationError(APIError):
    """The daemon rejected the credentials."""


class NotFoundError(APIError):
    """The requested object was not found within its scope."""


class AmbiguousProjectError(HolderError):
    """A project name matched more than one project."""

    def __init__(self, name: str, matches: tuple[Project, ...]) -> None:
        self.name = name
        self.matches = matches
        super().__init__(f"{len(matches)} projects are named {name!r}")


class AmbiguousCardReferenceError(HolderError):
    """A card reference matched more than one card in the project."""

    def __init__(
        self, reference: str, candidates: tuple[CardReferenceCandidate, ...]
    ) -> None:
        self.reference = reference
        self.candidates = candidates
        super().__init__(f"Card reference {reference!r} is ambiguous")
