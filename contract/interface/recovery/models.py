"""Export and restore an encrypted project's recovery token."""

from typing import Annotated, Literal

from authoring import Field, Record

from ..projects.ids import ProjectId


class RecoveryTokenExportRequest(Record):
    """PIN used to wrap the project key, and who the file is for."""

    pin: str
    """User-provided PIN used to wrap or unwrap the key. Ignored, and may be empty, for a plain project, whose file holds
    no key."""
    purpose: Literal["share", "recover"] = "share"
    """Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its owner keeps, to
    open the project again on a device of their own."""


class RecoveryTokenImportRequest(Record):
    """PIN and recovery key message to restore."""

    pin: str
    """PIN the key was wrapped with. Ignored, and may be empty, for a plain project, whose file holds no key."""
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
