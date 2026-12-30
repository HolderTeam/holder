"""Errors particular to recovery tokens."""

from authoring import HolderError


class RecoveryTokenFromAnotherVersion(HolderError):
    """The recovery token was made by an older or newer Holder. The message says which, and what to do, for the user."""


class RecoveryTokenInvalid(HolderError):
    """The recovery token or its password is invalid, or the token belongs to another project."""
