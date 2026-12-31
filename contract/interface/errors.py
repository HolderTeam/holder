"""The error kinds shared by every domain's operations, besides an invalid argument.

An error particular to one domain is declared in that domain's errors.py.

Each names a condition the caller can act on, not how a transport reports it; app.py gives each
its HTTP status.
"""

from authoring import HolderError


class NotFound(HolderError):
    """The thing asked for does not exist, or is in the trash."""


class Conflict(HolderError):
    """The request conflicts with what exists: what would be created already exists, such as a card with the same ID or file, or the thing to change is not in the state the request needs, such as restoring a card that is not in the trash, or removing a tag that a card would still carry in its prose."""


class AccessDenied(HolderError):
    """The Git server answered, but doesn't let this device do it: it doesn't know the device's key or sign-in, only lets it read, or shows it no such repository. Trying again helps only once that is changed on the server."""


class KeyringUnavailable(HolderError):
    """The keyring that holds an encrypted project's key cannot be used: it is locked, or this device has none."""


class KeyMissing(HolderError):
    """An encrypted project's key is not on this device; the project's recovery token restores it."""


class DataCorrupted(HolderError):
    """A project's stored data is damaged or unsafe: an encrypted file does not decrypt or holds
    plaintext, or the YAML at the top of a card's file cannot be read."""


class RepositoryLocked(HolderError):
    """Git's lock files stop Holder changing the project: another program is using its repository, or one stopped before it finished and left them behind. The change is not saved. Trying again works once the other program is done; if none is running, clear_git_locks removes them."""
