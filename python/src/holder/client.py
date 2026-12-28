"""Connection and request handling for the synchronous Holder client."""

from __future__ import annotations

import json
import subprocess
from collections.abc import Iterator
from contextlib import ExitStack, contextmanager
from os import PathLike, fspath
from pathlib import Path
from tempfile import TemporaryDirectory
from typing import Any, BinaryIO, Self, TypedDict, cast

import httpx

from ._streams import atomic_binary_output, stream_failure, write_asset_chunks
from ._workspace_adapters import (
    PROJECT_HISTORY_LIMIT,
    ResourceCreateBody,
    ResourceUpdateBody,
    StorageLocationCreateBody,
    StorageLocationUpdateBody,
    read_calendar,
    read_card_attachments,
    read_milestones_by_day,
    read_milestones_by_instant,
    read_project_history,
    read_project_tags,
    read_resource,
    read_resource_backlinks,
    read_resource_history_list,
    read_resource_history_snapshot,
    read_resource_search,
    read_resources,
    read_storage_location,
    read_storage_locations,
    write_card_attach,
    write_card_detach,
    write_resource_create,
    write_resource_delete,
    write_resource_history_restore,
    write_resource_update,
    write_storage_location_create,
    write_storage_location_delete,
    write_storage_location_update,
)
from ._workspace_contract import (
    AssetImport,
    Calendar,
    HistoryObjectKind,
    Link,
    LinkKindLabels,
    Milestone,
    NewResource,
    ProjectHistoryPage,
    ProjectListOrder,
    ProjectUpdate,
    ResourceHistoryPage,
    ResourceHistoryRestoreResult,
    ResourceHistorySnapshot,
    ResourceUpdate,
    SearchPdfMatch,
    SearchResource,
    TagCount,
    TrashDeleteResult,
    TrashItemType,
)
from ._workspace_contract import Project as ProjectRecord
from ._workspace_contract import ProjectStorageLocation as StorageLocationRecord
from ._workspace_contract import Resource as ResourceRecord
from ._workspace_contract import TrashItem as TrashItemRecord
from .cards import CardOperations, EmbeddedWorkspace, _DaemonCards, open_workspace
from .changes import Changes
from .exceptions import (
    APIError,
    AuthenticationError,
    ClosedError,
    ConnectionError,
    DaemonUnavailableError,
    NotFoundError,
    ProtocolError,
)
from .exports import ProjectRecords, _export_project_records
from .generated import AuthenticatedClient
from .generated.api.default import (
    delete_projects_project_id_trash_type_id,
    get_imports_job_id,
    get_link_kinds,
    get_projects,
    get_projects_project_id,
    get_projects_project_id_recovery_snapshot,
    get_resources_resource_id_assets_asset_id_content,
    get_search_pdf_pages,
    get_translation_primary_language,
    get_trash,
    patch_projects_project_id,
    post_imports,
    post_projects,
    put_locations_location_id_binding,
    put_translation_primary_language,
)
from .generated.models import (
    AssetImportRequest,
    ErrorResponse,
    GetProjectsOrderType0,
    LocationBindingRequest,
    LocationBindingRequestValues,
    LocationProvider,
    NewProject,
    PrivacyMode,
)
from .generated.models import (
    PrimaryTranslationLanguage as HTTPPrimaryTranslationLanguage,
)
from .generated.models import (
    PrimaryTranslationSettings as HTTPPrimaryTranslationSettings,
)
from .generated.models import ProjectUpdate as HTTPProjectUpdate
from .generated.models import TrashItemType as HTTPTrashItemType
from .generated.streams import StreamError
from .generated.types import UNSET
from .messages import Messages
from .models.import_job import _select_asset_location, _source_path, _wait_for_import
from .models.intelligence_device import HolderIntelligence
from .models.project import Project, ProjectCollection
from .recovery_bundle import _download_recovery_bundle


class PrimaryTranslationSettings(TypedDict):
    """The daemon's automatic translation target and the available target tags."""

    language: str
    supported_languages: list[str]


class Holder:
    """Control your local knowledge, or connect with an explicit URL/token pair.

    Use as a context manager. Collection queries run only when consumed.
    Local discovery requires holderctl on PATH (or the holderctl argument).
    """

    def __init__(
        self,
        *,
        url: str | None = None,
        token: str | None = None,
        holderctl: str = "holderctl",
        timeout: float | httpx.Timeout = 10.0,
        transport: httpx.BaseTransport | None = None,
    ) -> None:
        if (url is None) != (token is None):
            raise ValueError("Supply url and token together, or omit both")
        self._url = url
        self._token = token
        self._local = url is None
        self._holderctl = holderctl
        self._timeout = timeout
        self._transport = transport
        self._client: AuthenticatedClient | None = None
        self._closed = False
        self.card_operations: CardOperations = _DaemonCards(self)
        self.projects = ProjectCollection(self)
        self.messages = Messages(self)
        self.changes = Changes(self)
        self.intelligence = HolderIntelligence(self)

    def _command(self, *args: str) -> str:
        try:
            result = subprocess.run(
                [self._holderctl, *args],
                capture_output=True,
                text=True,
                timeout=65,
                check=False,
            )
        except FileNotFoundError:
            error = DaemonUnavailableError if args[0] == "ensure" else ConnectionError
            raise error(
                "Could not find holderctl; install Holder or supply url and token"
            ) from None
        except (OSError, subprocess.TimeoutExpired):
            raise ConnectionError(
                "Could not run holderctl; install Holder or supply url and token"
            ) from None
        # holderctl ensure documents exit 14 as daemon_not_found.
        if args[0] == "ensure" and result.returncode == 14:
            raise DaemonUnavailableError(
                "holderctl could not find a local Holder daemon"
            )
        if result.returncode:
            # CLI output and stderr may contain local credentials; never echo them.
            raise ConnectionError(
                f"holderctl {args[0]} failed (exit {result.returncode})"
            )
        return result.stdout

    def _discover(self) -> None:
        try:
            result = json.loads(
                self._command(
                    "ensure",
                    "--json",
                    "--api-min",
                    "0.1",
                    "--api-max-exclusive",
                    "1.0",
                )
            )
            url = result["daemon"]["url"]
            if result.get("ok") is not True or not isinstance(url, str) or not url:
                raise ValueError
            token = self._command("token").strip()
            if not token:
                raise ValueError
        except (ValueError, KeyError, TypeError):
            raise ConnectionError(
                "holderctl did not return valid daemon connection details"
            ) from None
        self._url, self._token = url, token

    def _connect(self) -> None:
        if self._local:
            self._discover()
        self._client = AuthenticatedClient(
            base_url=self._url,
            token=self._token,
            timeout=httpx.Timeout(self._timeout),
            httpx_args={"transport": self._transport} if self._transport else {},
        )
        self._client.__enter__()

    def __enter__(self) -> Self:
        if self._closed or self._client is not None:
            raise ClosedError("Holder contexts cannot be reused")
        self._connect()
        return self

    def __exit__(self, *args: object) -> None:
        self._closed = True
        if self._client is not None:
            self._client.__exit__(*args)

    def _active(self) -> AuthenticatedClient:
        if self._closed or self._client is None:
            raise ClosedError("Use Holder inside with Holder(...) as h")
        return self._client

    def __iter__(self) -> Iterator[Project]:
        return iter(self.projects)

    def get_primary_translation_language(self) -> PrimaryTranslationSettings:
        """Read the daemon's target language and supported targets."""
        settings = self._call(
            get_translation_primary_language, raw_response_type=HTTPPrimaryTranslationSettings
        )
        return cast("PrimaryTranslationSettings", settings.to_dict())

    def set_primary_translation_language(
        self, language: str, *, seed_if_unset: bool = False
    ) -> PrimaryTranslationSettings:
        """Save one of the daemon's supported targets for automatic translation."""
        settings = self._call(
            put_translation_primary_language,
            body=HTTPPrimaryTranslationLanguage(
                language=language, seed_if_unset=True if seed_if_unset else UNSET
            ),
            raw_response_type=HTTPPrimaryTranslationSettings,
            write=True,
        )
        return cast("PrimaryTranslationSettings", settings.to_dict())

    def list_projects(
        self,
        *,
        name: str | None = None,
        updated_after: int | None = None,
        updated_before: int | None = None,
        order: ProjectListOrder = None,
    ) -> list[ProjectRecord]:
        """List detached project records with optional name and update-time filters."""
        projects: list[ProjectRecord] = []
        page_size = 100
        selected_order = None if order is None else GetProjectsOrderType0(order)
        for offset in range(0, 2**31, page_size):
            page = self._call(
                get_projects, name=name, updated_after=updated_after,
                updated_before=updated_before, order=selected_order, limit=page_size, offset=offset,
            )
            projects.extend(cast("ProjectRecord", item.to_dict()) for item in page)
            if len(page) < page_size:
                return projects
        raise OverflowError("too many projects to list")

    def get_project(self, project_id: str) -> ProjectRecord:
        """Fetch a detached project record by its ID."""
        project = self._call(get_projects_project_id, project_id)
        return cast("ProjectRecord", project.to_dict())

    def update_project(self, project_id: str, update: ProjectUpdate) -> ProjectRecord:
        """Commit project setting changes and return the updated record."""
        project = self._call(
            patch_projects_project_id, project_id, body=HTTPProjectUpdate(**update), write=True
        )
        return cast("ProjectRecord", project.to_dict())

    def list_project_history(
        self,
        project_id: str,
        *,
        limit: int = PROJECT_HISTORY_LIMIT,
        cursor: str | None = None,
        kind: HistoryObjectKind | None = None,
    ) -> ProjectHistoryPage:
        """List saved project activity, newest first, optionally filtered by object kind."""
        result = read_project_history(self._call, project_id, limit=limit, cursor=cursor, kind=kind)
        return cast("ProjectHistoryPage", result.to_dict())

    def list_resource_history(
        self, project_id: str, resource_id: str, *, limit: int = 50, cursor: str | None = None
    ) -> ResourceHistoryPage:
        """Read one page of saved resource metadata revisions."""
        result = read_resource_history_list(
            self._call, project_id, resource_id, limit=limit, cursor=cursor
        )
        return cast("ResourceHistoryPage", result.to_dict())

    def get_resource_history_snapshot(
        self, project_id: str, resource_id: str, oid: str
    ) -> ResourceHistorySnapshot:
        """Read saved resource metadata at a revision."""
        result = read_resource_history_snapshot(self._call, project_id, resource_id, oid)
        return cast("ResourceHistorySnapshot", result.to_dict())

    def restore_resource_history_snapshot(
        self, project_id: str, resource_id: str, oid: str
    ) -> ResourceHistoryRestoreResult:
        """Restore saved Resource metadata as a new commit."""
        result = write_resource_history_restore(self._call, project_id, resource_id, oid)
        return cast("ResourceHistoryRestoreResult", result.to_dict())

    def list_resources(self, project_id: str) -> list[ResourceRecord]:
        """List a project's resources and their asset metadata."""
        resources = read_resources(self._call, project_id)
        return [cast("ResourceRecord", resource.to_dict()) for resource in resources]

    def search_resources(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchResource]:
        """Search a project's resource metadata in relevance order."""
        results = read_resource_search(self._call, project_id, q, limit=limit, offset=offset)
        return [cast("SearchResource", result.to_dict()) for result in results]

    def search_pdf_pages(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchPdfMatch]:
        """Search saved extracted and translated PDF text by page, in relevance order."""
        results = self._call(
            get_search_pdf_pages, project_id=project_id, q=q, limit=limit, offset=offset
        )
        return [cast("SearchPdfMatch", result.to_dict()) for result in results]

    def get_resource(self, project_id: str, resource_id: str) -> ResourceRecord:
        """Fetch a resource and its asset metadata, scoped to its project."""
        resource = read_resource(self._call, project_id, resource_id)
        return cast("ResourceRecord", resource.to_dict())

    def create_resource(self, project_id: str, resource: NewResource) -> ResourceRecord:
        """Create a resource and return its record."""
        result = write_resource_create(
            self._call, project_id, ResourceCreateBody.from_dict(resource)
        )
        return cast("ResourceRecord", result.to_dict())

    def update_resource(
        self, project_id: str, resource_id: str, update: ResourceUpdate
    ) -> ResourceRecord:
        """Update a resource, retaining fields and metadata names left out."""
        result = write_resource_update(
            self._call, project_id, resource_id, ResourceUpdateBody.from_dict(update)
        )
        return cast("ResourceRecord", result.to_dict())

    def delete_resource(self, project_id: str, resource_id: str) -> ResourceRecord:
        """Delete a resource and its links, retaining stored copies of its files."""
        result = write_resource_delete(self._call, project_id, resource_id)
        return cast("ResourceRecord", result.to_dict())

    def list_resource_backlinks(
        self, project_id: str, resource_id: str, *, include_deleted: bool = False
    ) -> list[Link]:
        """List links and attachments to a resource, newest first."""
        links = read_resource_backlinks(
            self._call,
            project_id,
            resource_id,
            include_deleted=include_deleted,
        )
        return [cast("Link", link.to_dict()) for link in links]

    def list_card_resources(
        self, project_id: str, card_id: str
    ) -> list[ResourceRecord]:
        """List the resources attached to a live card."""
        resources = read_card_attachments(self._call, project_id, card_id)
        return [cast("ResourceRecord", resource.to_dict()) for resource in resources]

    def attach_card_resource(
        self, project_id: str, card_id: str, resource_id: str
    ) -> list[ResourceRecord]:
        """Attach a project resource and return the card's current attachments."""
        resources = write_card_attach(
            self._call,
            project_id,
            card_id,
            resource_id,
        )
        return [cast("ResourceRecord", resource.to_dict()) for resource in resources]

    def detach_card_resource(
        self, project_id: str, card_id: str, resource_id: str
    ) -> list[ResourceRecord]:
        """Detach a resource, keeping it in the project, and return the remaining attachments."""
        resources = write_card_detach(
            self._call,
            project_id,
            card_id,
            resource_id,
        )
        return [cast("ResourceRecord", resource.to_dict()) for resource in resources]

    def download_recovery_snapshot(self, project_id: str) -> str:
        """Download a project's live recovery snapshot as UTF-8 JSON Lines.

        Cards, people and claims are plaintext, including for encrypted projects. Asset bytes
        are not included. The text download is capped at 2 MiB.
        """
        payload = self._call(
            get_projects_project_id_recovery_snapshot,
            project_id,
            stream=UNSET,
            response_media_type="application/octet-stream",
        )
        try:
            return payload.decode("utf-8")
        except UnicodeDecodeError:
            raise ProtocolError(
                "Invalid UTF-8 recovery snapshot from the daemon"
            ) from None

    def copy_project_to(
        self, project: Project | str, workspace: EmbeddedWorkspace, *, name: str
    ) -> Project:
        """Copy live cards, people and claims into a new plain project in a private workspace.

        Returns the new project in the workspace. The daemon captures one
        consistent snapshot. Transfer and restore use a private temporary file,
        which is removed when the call ends. The copy includes linked and cited resource
        declarations. Asset bytes stay in their original locations.

        Pass a Project obtained from this session, or a project ID.
        """
        if not isinstance(workspace, EmbeddedWorkspace):
            raise TypeError("Supply an open private workspace from open_workspace()")
        if isinstance(project, Project):
            if project._holder is not self:
                raise TypeError("Supply a Project from this Holder session or a project ID")
            project_id = project.id
        elif isinstance(project, str):
            project_id = project
        else:
            raise TypeError("project must be a Project or a project ID string")
        # Check restore support before downloading a potentially large snapshot.
        workspace._native_operation("restore_recovery_snapshot_file")
        with TemporaryDirectory(prefix="holder-recovery-") as temporary:
            path = Path(temporary) / "snapshot.jsonl"
            with path.open("xb") as output:
                self._write_recovery_snapshot(project_id, output)
            return workspace._restore_recovery_snapshot_file(str(path), name=name)

    def _write_recovery_snapshot(self, project_id: str, output: BinaryIO) -> None:
        client = self._active()
        for attempt in range(2):
            try:
                with get_projects_project_id_recovery_snapshot.stream(
                    project_id, client=client, stream=True
                ) as download:
                    media_type = download.response.headers.get(
                        "content-type", ""
                    ).split(";", 1)[0]
                    if (
                        download.response.status_code != 200
                        or media_type.strip().lower() != "application/octet-stream"
                    ):
                        raise ProtocolError("Invalid daemon download response")
                    download.write_to(output, chunk_size=64 * 1024)
                return
            except StreamError as error:
                if error.status_code == 401 and self._local and attempt == 0:
                    self._refresh_http_client(client)
                    continue
                raise stream_failure(
                    error, "Invalid daemon download response"
                ) from None
            except httpx.TransportError:
                raise ConnectionError(
                    "Could not download the Holder recovery snapshot"
                ) from None
            except (ValueError, KeyError, TypeError):
                raise ProtocolError("Invalid daemon download response") from None

    def list_storage_locations(self, project_id: str) -> list[StorageLocationRecord]:
        """List a project's storage declarations, most recently updated first."""
        locations = read_storage_locations(self._call, project_id).data
        return [cast("StorageLocationRecord", location.to_dict()) for location in locations]

    def get_storage_location(self, project_id: str, location_id: str) -> StorageLocationRecord:
        """Read a storage declaration and its device binding status."""
        location = read_storage_location(self._call, location_id)
        if location.project_id != project_id:
            raise NotFoundError(404, "not_found", "Location not found in this project")
        return cast("StorageLocationRecord", location.to_dict())

    def create_local_storage_location(
        self, project_id: str, *, name: str
    ) -> StorageLocationRecord:
        """Declare a local-directory location. Bind it to a path on the daemon host before importing."""
        location = write_storage_location_create(
            self._call,
            StorageLocationCreateBody(
                project_id=project_id, name=name, provider=LocationProvider.LOCAL_DIRECTORY
            ),
        )
        return cast("StorageLocationRecord", location.to_dict())

    def bind_local_storage_location(
        self,
        project_id: str,
        location_id: str,
        root_path: str | PathLike[str],
        *,
        preview: str | None = None,
    ) -> StorageLocationRecord:
        """Bind a local-directory declaration to a path on the daemon host."""
        path = fspath(root_path)
        if not isinstance(path, str) or not path:
            raise ValueError("root_path must be a nonempty text path")
        location = self.get_storage_location(project_id, location_id)
        if location["provider"] != "local_directory":
            raise ValueError("The storage location must use local_directory")
        self._call(
            put_locations_location_id_binding,
            location_id,
            body=LocationBindingRequest(
                values=LocationBindingRequestValues.from_dict({"root_path": path}),
                preview=UNSET if preview is None else preview,
            ),
            write=True,
        )
        return self.get_storage_location(project_id, location_id)

    def rename_storage_location(
        self, project_id: str, location_id: str, *, name: str
    ) -> StorageLocationRecord:
        """Change the display name and return the updated declaration."""
        self.get_storage_location(project_id, location_id)
        location = write_storage_location_update(
            self._call, location_id, StorageLocationUpdateBody(name=name)
        )
        return cast("StorageLocationRecord", location.to_dict())

    def delete_storage_location(self, project_id: str, location_id: str) -> str:
        """Remove an unused storage declaration and return its ID."""
        self.get_storage_location(project_id, location_id)
        result = write_storage_location_delete(self._call, location_id)
        return result.location_id

    def import_asset_file(
        self,
        project_id: str,
        card_id: str,
        source: str | PathLike[str],
        *,
        location_id: str | None = None,
    ) -> AssetImport:
        """Import and attach a file readable by the daemon host.

        By default, uses the bound preferred location or the only bound location.
        Waits up to five minutes. If waiting times out, the import job can continue.
        """
        path = _source_path(source)
        if location_id is None:
            locations = read_storage_locations(self._call, project_id)
            location_id = _select_asset_location(
                (location.location_id for location in locations.data if location.bound),
                preferred_id=locations.preferred_location_id,
            )
        job = self._call(
            post_imports,
            body=AssetImportRequest(
                project_id=project_id,
                card_id=card_id,
                location_id=location_id,
                source_path=path,
            ),
            write=True,
        )
        job_id = job.job_id
        result = _wait_for_import(job, lambda: self._call(get_imports_job_id, job_id), job_id)
        if result.status == "failed":
            raise APIError(500, "asset_import_failed", result.error or "Asset import failed")
        if not result.resource_id or not result.asset_id:
            raise ProtocolError("Completed asset import did not return resource and asset IDs")
        return {
            "resource_id": result.resource_id,
            "asset_id": result.asset_id,
            "duplicate_reused": result.duplicate_reused,
            "link_created": result.link_created,
        }

    def download_asset(
        self,
        resource_id: str,
        asset_id: str,
        destination: BinaryIO,
        *,
        placement_id: str | None = None,
    ) -> int:
        """Write a verified asset's plaintext bytes to an open binary file.

        The daemon selects a stored placement unless one is supplied. Returns
        the number of bytes written. If the transfer fails, discard any bytes
        already written to the destination.
        """
        client = self._active()
        retry_auth = self._local
        while True:
            try:
                with get_resources_resource_id_assets_asset_id_content.stream(
                    resource_id, asset_id, client=client, placement_id=placement_id
                ) as stream:
                    if stream.response.status_code != 200:
                        raise ProtocolError("Invalid asset download response")
                    return write_asset_chunks(stream.iter_bytes(), destination)
            except StreamError as error:
                if error.status_code != 401 or not retry_auth:
                    raise stream_failure(error, "Invalid asset download response") from None
                retry_auth = False
                self._refresh_http_client(client)
            except httpx.TransportError:
                raise ConnectionError("Could not download the asset from the Holder daemon") from None

    def download_asset_to(
        self,
        resource_id: str,
        asset_id: str,
        path: str | PathLike[str],
        *,
        placement_id: str | None = None,
    ) -> Path:
        """Save a verified asset to a path, replacing it only on success."""
        destination = Path(path)
        with atomic_binary_output(destination) as output:
            self.download_asset(resource_id, asset_id, output, placement_id=placement_id)
        return destination

    def download_recovery_bundle(
        self, project_id: str, destination: str | PathLike[str]
    ) -> None:
        """Save a recovery snapshot and its verified plaintext assets as a ZIP.

        The destination is replaced only after every asset has been verified
        against the snapshot and the archive has been closed successfully.
        """
        _download_recovery_bundle(self, project_id, destination)

    def create_plain_project(self, *, name: str) -> ProjectRecord:
        """Create a project whose files are stored without encryption."""
        project = self._call(
            post_projects,
            body=NewProject(name=name, privacy_mode=PrivacyMode.PLAIN),
            write=True,
        )
        return cast("ProjectRecord", project.to_dict())

    def list_trash(
        self, project_id: str, *, type: str | None = None
    ) -> list[TrashItemRecord]:
        """List detached Trash records, optionally filtered by item type."""
        items = self._call(get_trash, project_id=project_id, type_=type)
        return [cast("TrashItemRecord", item.to_dict()) for item in items]

    def delete_trash_item(
        self, project_id: str, item_id: str, *, type: TrashItemType
    ) -> TrashDeleteResult:
        """Permanently remove a trashed item. Old card revisions remain in Git."""
        removed = self._call(
            delete_projects_project_id_trash_type_id,
            project_id,
            HTTPTrashItemType(type),
            item_id,
            write=True,
        )
        return cast("TrashDeleteResult", removed.to_dict())

    def list_project_tags(self, project_id: str) -> list[TagCount]:
        """List project tags and their live card counts."""
        tags = read_project_tags(self._call, project_id)
        return [cast("TagCount", tag.to_dict()) for tag in tags]

    def list_link_kinds(self) -> list[LinkKindLabels]:
        """List Holder's known link kinds and their forward and reverse labels."""
        kinds = self._call(get_link_kinds)
        return [cast("LinkKindLabels", kind.to_dict()) for kind in kinds]

    def list_milestones_by_day(
        self, project_id: str, first_day: str, last_day: str, *, role: str | None = None
    ) -> list[Milestone]:
        """List milestones with a calendar day in the inclusive range."""
        rows = read_milestones_by_day(
            self._call,
            project_id,
            first_day=first_day,
            last_day=last_day,
            role=role,
        )
        return [cast("Milestone", row.to_dict()) for row in rows]

    def list_milestones_by_instant(
        self,
        project_id: str,
        first_instant: int,
        last_instant: int,
        *,
        role: str | None = None,
    ) -> list[Milestone]:
        """List milestones with a Unix timestamp in the inclusive range."""
        rows = read_milestones_by_instant(
            self._call,
            project_id,
            first_instant=first_instant,
            last_instant=last_instant,
            role=role,
        )
        return [cast("Milestone", row.to_dict()) for row in rows]

    def get_calendar(
        self,
        project_id: str,
        first_day: str,
        last_day: str,
        *,
        time_zone: str | None = None,
        include_cards: bool = True,
    ) -> Calendar:
        """Read milestones and card changes over an inclusive window of days; with
        include_cards false, only the milestones."""
        result = read_calendar(
            self._call,
            project_id,
            first_day=first_day,
            last_day=last_day,
            time_zone=time_zone,
            include_cards=include_cards,
        )
        return cast("Calendar", result.to_dict())

    def export_project_records(
        self, project_id: str, *, include_content: bool = False, include_resources: bool = False
    ) -> ProjectRecords:
        """Collect detached records for a project's live cards.

        Each read uses current data. Edits during export can affect the result.
        Card bodies and resource records are optional.
        """
        return _export_project_records(
            self, project_id, include_content=include_content, include_resources=include_resources
        )

    def _refresh_http_client(self, client: AuthenticatedClient) -> None:
        self._discover()
        # Keep the connection pool and custom transport when the daemon restarts.
        http_client = client.get_httpx_client()
        http_client.base_url = self._url
        http_client.headers["Authorization"] = f"Bearer {self._token}"

    def _call(
        self,
        endpoint: Any,
        *args: Any,
        write: bool = False,
        return_envelope: bool = False,
        raw_response_type: type | None = None,
        response_media_type: str | None = None,
        **kwargs: Any,
    ) -> Any:
        client = self._active()
        for attempt in range(2):
            try:
                response = endpoint.sync_detailed(*args, client=client, **kwargs)
            except httpx.TransportError:
                raise ConnectionError(
                    "Could not communicate with the Holder daemon"
                ) from None
            except (ValueError, KeyError, TypeError):
                raise ProtocolError("Invalid daemon response") from None
            if (
                response.status_code == 401
                and self._local
                and not write
                and attempt == 0
            ):
                self._refresh_http_client(client)
                continue
            if isinstance(response.parsed, ErrorResponse):
                error = response.parsed.error
                error_type = {401: AuthenticationError, 404: NotFoundError}.get(
                    response.status_code, APIError
                )
                raise error_type(int(response.status_code), error.code, error.message)
            if response.status_code >= 400:
                error_type = {401: AuthenticationError, 404: NotFoundError}.get(
                    response.status_code, APIError
                )
                # Undocumented statuses are not parsed by generated endpoints.
                try:
                    error = ErrorResponse.from_dict(json.loads(response.content)).error
                except (ValueError, KeyError, TypeError, AttributeError):
                    error = None
                if error is not None:
                    raise error_type(
                        int(response.status_code), error.code, error.message
                    )
                raise error_type(
                    int(response.status_code), "http_error", "Daemon request failed"
                )
            if response_media_type is not None:
                media_type = response.headers.get("content-type", "").split(";", 1)[0]
                if response.status_code != 200 or media_type.strip().lower() != response_media_type:
                    raise ProtocolError("Invalid daemon download response")
                return response.content
            if raw_response_type is not None:
                if not isinstance(response.parsed, raw_response_type):
                    raise ProtocolError("Invalid daemon success response")
                return response.parsed
            if (
                response.parsed is None
                or getattr(response.parsed, "ok", None) is not True
            ):
                raise ProtocolError("Invalid daemon success envelope")
            return response.parsed if return_envelope else response.parsed.data
        raise AuthenticationError(
            401, "unauthorized", "Daemon rejected refreshed credentials"
        )


@contextmanager
def open_session(
    *,
    fallback_workspace: str | PathLike[str] | None = None,
    url: str | None = None,
    token: str | None = None,
    holderctl: str = "holderctl",
    timeout: float | httpx.Timeout = 10.0,
    transport: httpx.BaseTransport | None = None,
) -> Iterator[Holder | EmbeddedWorkspace]:
    """Open a daemon session, with an optional private workspace for offline use.

    Use the private workspace only if local discovery finds no installed daemon.
    An explicit URL always selects HTTP. Backend selection ends at session entry.
    """
    daemon = Holder(
        url=url, token=token, holderctl=holderctl, timeout=timeout, transport=transport
    )
    with ExitStack() as stack:
        try:
            session: Holder | EmbeddedWorkspace = stack.enter_context(daemon)
        except DaemonUnavailableError:
            if fallback_workspace is None or url is not None:
                raise
            session = stack.enter_context(open_workspace(fallback_workspace))
        yield session
