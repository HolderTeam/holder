"""Export and restore an encrypted project's recovery token."""

from typing import Annotated, Literal

from authoring import Field, Record

from ..projects.ids import ProjectId


class GeneratedPassword(Record):
    """A password Core made up."""

    password: str
    """Six ordinary words in lower case, with a space between each. Nothing keeps a copy, so show it to the user."""


class RecoveryTokenExportRequest(Record):
    """Password for the file, and who the file is for."""

    pin: str
    """Password that will open the file, as typed: Core ignores spaces, invisible characters and the case of A to Z. At
    least 12 characters without those. Ignored, and may be empty, for a plain project, whose file holds no key."""
    purpose: Literal["share", "recover"] = "share"
    """Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its owner keeps, to
    open the project again on a device of their own."""


class RecoveryTokenImportRequest(Record):
    """Password and recovery key message to restore."""

    pin: str
    """Password the file was made with, as typed; Core ignores the same differences as when exporting. Ignored, and may be
    empty, for a plain project, whose file holds no key."""
    recovery_token: Annotated[str, Field(min_length=1)]
    """A Holder Message (.holder) of type recovery.key."""


class ProjectRecoveryTokenExportResult(Record):
    """A portable encrypted project key."""

    project_id: ProjectId
    """The project whose key was exported."""
    key_id: str
    """The encrypted project's key ID; empty for a plain project."""
    recovery_token: str
    """A Holder Message (.holder) of type recovery.key."""


class ProjectRecoveryTokenImportResult(Record):
    """The project whose key was restored."""

    project_id: ProjectId
    """The project whose key was restored."""


class RecoveryTokenGlobalImportResult(ProjectRecoveryTokenImportResult):
    """The result of restoring a token to this device."""

    project_created: bool
    """Whether this device made the project from the token."""
    remote_hint_present: bool
    """Whether the token names a Git remote."""
    remote_configured: bool
    """Whether that remote was configured."""
    remote_error: str | None
    """Why remote configuration failed, or null."""
    pull_status: Literal["not_attempted", "succeeded", "failed"]
    """Outcome of the attempted pull."""
    pull_error: str | None
    """Why pulling failed, or null."""
