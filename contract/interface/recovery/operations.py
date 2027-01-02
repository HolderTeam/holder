"""Recovery operations."""

from typing import Annotated

from fastapi import Body, Path, Query

from authoring import Bytes, Contract, Field, Int32
from authoring.routes import ErrorResponse

from ..errors import Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..projects.ids import ProjectId
from ..projects.models import Project, ProjectName
from .errors import RecoveryTokenFromAnotherVersion, RecoveryTokenInvalid
from .models import (
    GeneratedPassword,
    ProjectRecoveryTokenExportResult,
    ProjectRecoveryTokenImportResult,
    RecoveryTokenExportRequest,
    RecoveryTokenGlobalImportResult,
    RecoveryTokenImportRequest,
)
from .snapshot import BackupRestore, RecoverySnapshotPage, RecoverySnapshotRestore, RestoredBackup


def register(contract: Contract) -> None:
    @contract.core_operation(errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def read_recovery_snapshot(project_id: ProjectId, cursor: str | None = None,
                               limit: Annotated[Int32, Field(ge=1, le=500)] = 500) -> RecoverySnapshotPage:
        """Read up to limit records of a project's recovery snapshot.

        Store every line until next_cursor is null. People and claims have their own lines without
        card previews. The daemon serves the complete snapshot separately.

        The project can change between two pages. For the whole snapshot, use the last page's commit and the first
        page's synced_commit.
        """

    @contract.core_operation(errors=[RepositoryLocked])
    def restore_recovery_snapshot(request: RecoverySnapshotRestore) -> Project:
        """Make a new project from a recovery snapshot's lines and commit the restored cards to it.

        Cards, resources, assets, placements, locations, people and claims get new IDs. Links, evidence,
        milestone roles, relationships, holder://resource/ references and the card tree follow them.
        Supply lines of one version (1, 2 or 3) in any order. Claims and roles can outlive their
        targets. Each absent target gets one fresh ID without creating a record. Invalid records
        or missing required storage locations leave no project.
        The daemon does not serve this.
        """

    @contract.core_operation(
        errors=[Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, RepositoryLocked]
    )
    def restore_backup(request: BackupRestore) -> RestoredBackup:
        """Bring back a project from a device's backup, as that device had it.

        The project and its cards, resources, people and claims keep their IDs, unless something else here
        has one of them. The cards of a Home go into this device's Home. Restoring a backup again only
        adds cards that are no longer here, not even in the Trash.

        A project that is here already is never changed. If its history has the backup's commit, it has had
        everything in the backup, so nothing is added. Otherwise, the cards that don't read the same
        there go into a new project. Nothing is decided by dates.
        The daemon does not serve this.
        """

    @contract.core_operation(errors=[DataCorrupted, RepositoryLocked])
    def restore_recovery_bundle(
        request: RecoverySnapshotRestore, asset_directory: Annotated[str, Field(min_length=1)]
    ) -> Project:
        """Restore a plain project with verified local copies of its assets.

        The caller extracts each plaintext payload as a file named by its SHA-256 in
        asset_directory. Core checks the bytes, copies them into the private workspace,
        and replaces source placements with local ones. A failed restore leaves no project.
        """

    @contract.core_operation(errors=[DataCorrupted, RepositoryLocked])
    def restore_recovery_snapshot_file(
        snapshot_path: Annotated[str, Field(min_length=1)], project_name: ProjectName,
        asset_directory: Annotated[str, Field(min_length=1)] | None = None,
    ) -> Project:
        """Restore a local recovery JSON Lines file into a new unencrypted project.

        Uses the same ID remapping as restore_recovery_snapshot. The caller keeps the
        file unchanged for the duration of the call and owns its cleanup. Supply an
        asset directory with SHA-256-named plaintext files to verify and restore
        local copies of the assets in a private workspace.
        """

    @contract.route("GET", "/projects/{project_id}/recovery-snapshot", core=False,
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted], responses={
        413: {"model": ErrorResponse, "description": "The recovery snapshot exceeds 2 MiB."},
    })
    def download_recovery_snapshot(
        project_id: Annotated[ProjectId, Path()], stream: Annotated[bool, Query()] = False,
    ) -> Bytes:
        """Download a consistent recovery snapshot of the project's live cards, people and claims.

        Returns UTF-8 JSON lines. Card-only snapshots use version 1. People and claims have separate
        records from version 2. Milestone roles require version 3, resolved milestones version 4 and
        AI cards or threads version 5.
        The default response is capped at 2 MiB. With stream=true, the daemon captures to a temporary file
        before transferring it, and the total size is limited by available storage.
        An empty project returns zero bytes. The download includes plaintext names, claims and
        Markdown even for encrypted projects. It includes linked and cited resource declarations
        but omits asset bytes, credentials, private Home mappings, Git history, trash and AI messages.
        """

    @contract.route("POST", "/passwords/generate", context="none")
    def generate_password() -> GeneratedPassword:
        """Make up a password for a recovery file or an invitation.

        Six words chosen at random, which is too many to guess and few enough to write down. Each call
        gives another. It is not logged or stored.
        """

    @contract.route("POST", "/projects/{project_id}/recovery-token/export",
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted])
    def export_project_recovery_token(
        project_id: Annotated[ProjectId, Path()], request: Annotated[RecoveryTokenExportRequest, Body()],
    ) -> ProjectRecoveryTokenExportResult:
        """Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote travels
        without any user or password in it.

        A plain project's token holds no key and needs no password: it names the project and its Git remote, so another
        device with access to that remote can add the project. A plain project without a remote is InvalidArgument, as
        is an encrypted project with a password under 12 characters. A Home can only be exported to
        recover it: otherwise it is a Conflict.
        """


    @contract.route("POST", "/projects/{project_id}/recovery-token/import",
                    errors=[NotFound, RecoveryTokenInvalid, RecoveryTokenFromAnotherVersion, KeyringUnavailable,
                            DataCorrupted, RepositoryLocked])
    def import_project_recovery_token(
        project_id: Annotated[ProjectId, Path()], request: Annotated[RecoveryTokenImportRequest, Body()],
    ) -> ProjectRecoveryTokenImportResult:
        """Restore an encrypted project's key from a token for that project. A plain project's token holds no key, so
        it's RecoveryTokenInvalid."""


    @contract.route("POST", "/recovery-token/import",
                    errors=[NotFound, RecoveryTokenInvalid, RecoveryTokenFromAnotherVersion, KeyringUnavailable,
                            DataCorrupted, RepositoryLocked],
                    created_when="project_created")
    def import_recovery_token_global(request: Annotated[RecoveryTokenImportRequest, Body()]) -> RecoveryTokenGlobalImportResult:
        """Restore a token, finding its project here or making one from the token's metadata.

        If the token names a Git remote, configure it and attempt a pull. A project this device already has keeps its
        own remote: the token's only fills in a missing one. Remote and pull failures
        are reported in the result. Returns 201 when the project was created, otherwise 200. A plain project's token
        needs no password; one for a project this device holds in the other privacy mode is RecoveryTokenInvalid. A project
        removed from this device while the import waited is NotFound.
        """
