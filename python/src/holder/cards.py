"""Shared, project-scoped Card operations for live and embedded sessions."""

from __future__ import annotations

from collections.abc import Callable, Iterator
from importlib import import_module
from importlib.resources import files
from os import PathLike, fspath, getenv
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Lock
from typing import (
    TYPE_CHECKING,
    BinaryIO,
    Literal,
    Protocol,
    Self,
    TypedDict,
    Unpack,
    cast,
)
from weakref import WeakValueDictionary

from ._streams import write_asset_chunks
from ._workspace_adapters import (
    CALENDAR_OPERATION,
    CARD_BACKLINKS_OPERATION,
    CARD_BREADCRUMBS_OPERATION,
    CARD_COMPARE_OPERATION,
    CARD_HISTORY_RESTORE_OPERATION,
    CARD_LINK_ADD_OPERATION,
    CARD_LINK_REMOVE_OPERATION,
    CARD_LIST_OPERATION,
    CARD_SEARCH_OPERATION,
    CARD_SNAPSHOT_OPERATION,
    CARD_TAG_ADD_OPERATION,
    CARD_TAG_REMOVE_OPERATION,
    MILESTONES_BY_DAY_OPERATION,
    MILESTONES_BY_INSTANT_OPERATION,
    PROJECT_HISTORY_LIMIT,
    PROJECT_HISTORY_OPERATION,
    RESOURCE_BACKLINKS_OPERATION,
    RESOURCE_CREATE_OPERATION,
    RESOURCE_DELETE_OPERATION,
    RESOURCE_HISTORY_LIST_OPERATION,
    RESOURCE_HISTORY_RESTORE_OPERATION,
    RESOURCE_HISTORY_SNAPSHOT_OPERATION,
    RESOURCE_OPERATION,
    RESOURCE_SEARCH_OPERATION,
    RESOURCE_UPDATE_OPERATION,
    RESOURCES_OPERATION,
    CardCreateBody,
    CardUpdateBody,
    MilestoneCreateBody,
    MilestoneUpdateBody,
    build_card_link_body,
    build_card_move_body,
    read_card,
    read_card_backlinks,
    read_card_breadcrumbs,
    read_card_history_compare,
    read_card_history_list,
    read_card_history_snapshot,
    read_card_links,
    read_card_milestones,
    read_card_page,
    read_card_search,
    write_card_create,
    write_card_history_restore,
    write_card_link_add,
    write_card_link_remove,
    write_card_milestone_create,
    write_card_milestone_delete,
    write_card_milestone_update,
    write_card_move,
    write_card_restore,
    write_card_tag_add,
    write_card_tag_remove,
    write_card_trash,
    write_card_update,
)
from ._workspace_contract import (
    NATIVE_ERRORS,
    AssetImport,
    Calendar,
    Card,
    CardBreadcrumb,
    CardHistoryComparison,
    CardHistoryPage,
    CardHistoryRestoreResult,
    CardHistorySnapshot,
    CardListItem,
    CardMetadata,
    CardMove,
    CardOperations,
    CardReferenceCandidate,
    CardReferenceResolveData,
    CardReferenceResolveRequest,
    CardUpdate,
    HistoryObjectKind,
    Link,
    LinkKindLabels,
    LinkTargetType,
    Milestone,
    MilestoneDate,
    MilestonePerson,
    MilestoneResolution,
    MilestoneUpdate,
    NewCard,
    NewLink,
    NewMilestone,
    NewResource,
    Page,
    ProjectHistoryPage,
    ProjectListOrder,
    ProjectUpdate,
    ResourceHistoryPage,
    ResourceHistoryRestoreResult,
    ResourceHistorySnapshot,
    ResourceUpdate,
    SearchCard,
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
from ._workspace_objects import WorkspaceObjects, parse_workspace_response
from .exceptions import APIError, ClosedError, HolderError, NotFoundError, ProtocolError
from .exports import ProjectRecords, _export_project_records
from .generated.api.default import (
    get_projects_project_id_cards_card_id_metadata,
    post_card_references_resolve,
)
from .generated.models import (
    CardReferenceResolveRequest as HTTPCardReferenceResolveRequest,
)
from .generated.models import CardReferenceResolveRequestScope
from .generated.models import Project as HTTPProject
from .models.import_job import _select_asset_location, _source_path
from .models.project import Project, ProjectCollection
from .recovery_bundle import _extract_recovery_bundle

if TYPE_CHECKING:
    from .client import Holder

__all__ = [
    "Card",
    "CardBreadcrumb",
    "CardListItem",
    "CardMetadata",
    "CardMove",
    "CardOperations",
    "CardReferenceCandidate",
    "CardReferenceResolveData",
    "CardReferenceResolveRequest",
    "CardUpdate",
    "EmbeddedUnavailableError",
    "Link",
    "LinkTargetType",
    "Milestone",
    "MilestoneDate",
    "MilestonePerson",
    "MilestoneResolution",
    "MilestoneUpdate",
    "NewCard",
    "NewLink",
    "NewMilestone",
    "Page",
    "SearchCard",
    "open_workspace",
]


class EmbeddedUnavailableError(HolderError):
    """This installation cannot open an embedded Holder workspace."""


_workspace_registry_lock = Lock()
_open_workspaces: WeakValueDictionary[Path, EmbeddedWorkspace] = WeakValueDictionary()


class _DaemonCards:
    def __init__(self, holder: Holder) -> None:
        self._holder = holder

    def list_cards(
        self,
        project_id: str,
        *,
        parent: str | None = None,
        tag: str | None = None,
        order: Literal["card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"] = "card_id_asc",
        limit: int = 200,
        cursor: str | None = None,
        include_content: bool = False,
        include_child_count: bool = False,
        card_type: Literal["any", "ai", "thread", "script"] | None = None,
    ) -> Page[CardListItem]:
        result = read_card_page(
            self._holder._call,
            project_id,
            parent=parent,
            tag=tag,
            order=order,
            limit=limit,
            cursor=cursor,
            include_content=include_content,
            include_child_count=include_child_count,
            card_type=card_type,
        )
        return cast("Page[CardListItem]", result.to_dict())

    def search_cards(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchCard]:
        results = read_card_search(
            self._holder._call, project_id, q, limit=limit, offset=offset
        )
        return [cast("SearchCard", result.to_dict()) for result in results]

    def get_card(self, project_id: str, card_id: str) -> Card:
        result = read_card(self._holder._call, project_id, card_id)
        return cast("Card", result.to_dict())

    def get_card_metadata(self, project_id: str, card_id: str) -> CardMetadata:
        result = self._holder._call(
            get_projects_project_id_cards_card_id_metadata, project_id, card_id
        )
        return cast("CardMetadata", result.to_dict())

    def get_card_breadcrumbs(
        self, project_id: str, card_id: str
    ) -> list[CardBreadcrumb]:
        results = read_card_breadcrumbs(self._holder._call, project_id, card_id)
        return [cast("CardBreadcrumb", result.to_dict()) for result in results]

    def list_card_history(
        self, project_id: str, card_id: str, *, limit: int = 50, cursor: str | None = None
    ) -> CardHistoryPage:
        result = read_card_history_list(
            self._holder._call, project_id, card_id, limit=limit, cursor=cursor
        )
        return cast("CardHistoryPage", result.to_dict())

    def get_card_history_snapshot(
        self, project_id: str, card_id: str, oid: str
    ) -> CardHistorySnapshot:
        result = read_card_history_snapshot(self._holder._call, project_id, card_id, oid)
        return cast("CardHistorySnapshot", result.to_dict())

    def compare_card_history(
        self,
        project_id: str,
        card_id: str,
        to_oid: str,
        *,
        from_oid: str | None = None,
        mode: Literal["since", "change"] = "since",
    ) -> CardHistoryComparison:
        result = read_card_history_compare(
            self._holder._call,
            project_id,
            card_id,
            to_oid,
            from_oid=from_oid,
            mode=mode,
        )
        return cast("CardHistoryComparison", result.to_dict())

    def restore_card_history_snapshot(
        self, project_id: str, card_id: str, oid: str
    ) -> CardHistoryRestoreResult:
        result = write_card_history_restore(
            self._holder._call, project_id, card_id, oid
        )
        if result.card_id != card_id:
            raise ProtocolError("Restore returned a different card")
        return cast("CardHistoryRestoreResult", result.to_dict())

    def resolve_card_reference(
        self, request: CardReferenceResolveRequest
    ) -> CardReferenceResolveData:
        result = self._holder._call(
            post_card_references_resolve,
            body=HTTPCardReferenceResolveRequest(
                project_id=request["project_id"],
                reference=request["reference"],
                scope=CardReferenceResolveRequestScope(request["scope"]),
            ),
        )
        return cast("CardReferenceResolveData", result.to_dict())

    def create_card(self, project_id: str, card: NewCard) -> Card:
        result = write_card_create(
            self._holder._call, project_id, CardCreateBody(**card)
        )
        return cast("Card", result.to_dict())

    def update_card(self, project_id: str, card_id: str, update: CardUpdate) -> Card:
        result = write_card_update(
            self._holder._call, project_id, card_id, CardUpdateBody(**update)
        )
        return cast("Card", result.to_dict())

    def move_card(self, project_id: str, card_id: str, move: CardMove) -> Card:
        result = write_card_move(
            self._holder._call,
            project_id,
            card_id,
            build_card_move_body(move),
        )
        return cast("Card", result.to_dict())

    def trash_card(
        self,
        project_id: str,
        card_id: str,
        *,
        children: Literal["promote", "trash_subtree"] = "promote",
    ) -> Card:
        result = write_card_trash(self._holder._call, project_id, card_id, children=children)
        return cast("Card", result.to_dict())

    def restore_card(self, project_id: str, card_id: str) -> Card:
        result = write_card_restore(self._holder._call, project_id, card_id)
        return cast("Card", result.to_dict())

    def add_card_tag(self, project_id: str, card_id: str, tag: str) -> Card:
        result = write_card_tag_add(self._holder._call, project_id, card_id, tag)
        return cast("Card", result.to_dict())

    def remove_card_tag(self, project_id: str, card_id: str, tag: str) -> Card:
        result = write_card_tag_remove(self._holder._call, project_id, card_id, tag)
        return cast("Card", result.to_dict())

    def list_card_links(
        self, project_id: str, card_id: str, *, include_deleted: bool = False
    ) -> list[Link]:
        results = read_card_links(
            self._holder._call,
            project_id,
            card_id,
            include_deleted=include_deleted,
        )
        return [cast("Link", result.to_dict()) for result in results]

    def list_card_backlinks(
        self,
        project_id: str,
        card_id: str,
        *,
        scope: Literal["local", "external", "all_available"] = "local",
        include_deleted: bool = False,
    ) -> list[Link]:
        results = read_card_backlinks(
            self._holder._call,
            project_id,
            card_id,
            scope=scope,
            include_deleted=include_deleted,
        )
        return [cast("Link", result.to_dict()) for result in results]

    def add_card_link(self, project_id: str, card_id: str, link: NewLink) -> Link:
        result = write_card_link_add(
            self._holder._call, project_id, card_id, build_card_link_body(link)
        )
        return cast("Link", result.to_dict())

    def remove_card_link(
        self,
        project_id: str,
        card_id: str,
        target_type: LinkTargetType,
        target_id: str,
        *,
        kind: str = "ref",
        target_project_id: str | None = None,
    ) -> list[Link]:
        results = write_card_link_remove(
            self._holder._call,
            project_id,
            card_id,
            target_type,
            target_id,
            kind=kind,
            target_project_id=target_project_id,
        )
        return [cast("Link", result.to_dict()) for result in results]

    def list_card_milestones(self, project_id: str, card_id: str) -> list[Milestone]:
        results = read_card_milestones(self._holder._call, project_id, card_id)
        return [cast("Milestone", result.to_dict()) for result in results]

    def add_card_milestone(
        self, project_id: str, card_id: str, milestone: NewMilestone
    ) -> Milestone:
        result = write_card_milestone_create(
            self._holder._call,
            project_id,
            card_id,
            MilestoneCreateBody.from_dict(milestone),
        )
        return cast("Milestone", result.to_dict())

    def update_card_milestone(
        self, project_id: str, card_id: str, milestone_id: str, update: MilestoneUpdate
    ) -> Milestone:
        result = write_card_milestone_update(
            self._holder._call,
            project_id,
            card_id,
            milestone_id,
            MilestoneUpdateBody.from_dict(update),
        )
        return cast("Milestone", result.to_dict())

    def remove_card_milestone(
        self, project_id: str, card_id: str, milestone_id: str
    ) -> list[Milestone]:
        results = write_card_milestone_delete(
            self._holder._call, project_id, card_id, milestone_id
        )
        return [cast("Milestone", result.to_dict()) for result in results]


class _NativeContext(Protocol):
    def close(self) -> None: ...


class _ProjectPageOptions(TypedDict, total=False):
    name: str | None
    updated_after: int | None
    updated_before: int | None
    order: ProjectListOrder
    limit: int
    offset: int
    include_card_counts: bool


class EmbeddedWorkspace:
    """A session in an explicitly selected, private Holder data directory."""

    def __init__(self, data_dir: str | PathLike[str]) -> None:
        self._data_dir = data_dir
        self._workspace_key: Path | None = None
        self._context: _NativeContext | None = None
        self._closed = False
        self._native_error: type[RuntimeError] = RuntimeError
        self.card_operations: CardOperations = _EmbeddedCards(self)
        self._objects = WorkspaceObjects(self)
        self.projects: ProjectCollection = self._objects.projects

    def __iter__(self) -> Iterator[Project]:
        return iter(self.projects)

    def __enter__(self) -> Self:
        if self._closed or self._context is not None:
            raise ClosedError("Embedded workspace contexts cannot be reused")

        data_dir = fspath(self._data_dir)
        if not data_dir:
            raise ValueError("Supply a directory for the private Holder workspace")
        workspace = Path(data_dir).resolve()
        # Match the daemon's Paths::resolve("holder") and XDG data home rules.
        data_home = Path(getenv("XDG_DATA_HOME") or "")
        if not data_home.is_absolute():
            home = Path(getenv("HOME") or Path.home())
            data_home = home / ".local" / "share"
        server_dir = workspace / "server"
        desktop_db = (data_home / "holder" / "server" / "holder.db").resolve()
        if (server_dir / "holder.db").resolve() == desktop_db or (server_dir / "holder.json").is_file():
            raise ValueError(
                "The desktop Holder profile requires open_session(); "
                "choose a separate directory for open_workspace()"
            )

        package = f"{__package__}._embedded"
        native_module = f"{package}._native"
        try:
            native = import_module(native_module)
        except ImportError as error:
            if isinstance(error, ModuleNotFoundError) and error.name == native_module:
                raise EmbeddedUnavailableError(
                    "Embedded Holder support is unavailable. Install a compatible "
                    "native wheel or connect to a Holder daemon."
                ) from error
            raise EmbeddedUnavailableError(
                "The bundled Holder extension failed to load."
            ) from error

        if getattr(native, "WORKSPACE_BRIDGE_VERSION", None) != 1:
            raise EmbeddedUnavailableError(
                "This native Holder build is incompatible with the shared workspace API."
            )

        schema = files(package).joinpath("_schema.sql").read_text(encoding="utf-8")
        workspace_key = (server_dir / "holder.lock").resolve()
        with _workspace_registry_lock:
            if workspace_key in _open_workspaces:
                raise APIError(409, "conflict", "Holder workspace is in use")
            _open_workspaces[workspace_key] = self
        try:
            self._context = native.Context(fspath(workspace), schema)
        except native.HolderError as error:
            if getattr(error, "native_status", None) == 4090:
                raise APIError(409, "conflict", str(error)) from error
            raise
        finally:
            if self._context is None:
                with _workspace_registry_lock:
                    del _open_workspaces[workspace_key]
        self._workspace_key = workspace_key
        self._native_error = native.HolderError
        return self

    def __exit__(self, *args: object) -> None:
        self.close()

    def close(self) -> None:
        """Release the private session and keep its data."""
        if self._closed:
            return
        self._closed = True
        if self._context is not None:
            self._context.close()
        if self._workspace_key is not None:
            with _workspace_registry_lock:
                del _open_workspaces[self._workspace_key]
            self._workspace_key = None

    def list_projects(
        self,
        *,
        name: str | None = None,
        updated_after: int | None = None,
        updated_before: int | None = None,
        order: ProjectListOrder = None,
    ) -> list[ProjectRecord]:
        """List detached project records with optional name and update-time filters."""
        return cast(
            "list[ProjectRecord]",
            self._call(
                "list_projects", name=name, updated_after=updated_after,
                updated_before=updated_before, order=order,
            ),
        )

    def get_project(self, project_id: str) -> ProjectRecord:
        """Fetch a detached project record by its ID."""
        return cast("ProjectRecord", self._call("get_project", project_id))

    def _list_project_page(self, **params: Unpack[_ProjectPageOptions]) -> object:
        return self._call("list_projects", **params)

    def update_project(self, project_id: str, update: ProjectUpdate) -> ProjectRecord:
        """Commit project setting changes and return the updated record."""
        return cast("ProjectRecord", self._call("update_project", project_id, **update))

    def list_project_history(
        self,
        project_id: str,
        *,
        limit: int = PROJECT_HISTORY_LIMIT,
        cursor: str | None = None,
        kind: HistoryObjectKind | None = None,
    ) -> ProjectHistoryPage:
        """List saved project activity, newest first, optionally filtered by object kind."""
        return cast(
            "ProjectHistoryPage",
            self._call(PROJECT_HISTORY_OPERATION, project_id, limit=limit, cursor=cursor, kind=kind),
        )

    def list_resource_history(
        self, project_id: str, resource_id: str, *, limit: int = 50, cursor: str | None = None
    ) -> ResourceHistoryPage:
        """Read one page of saved resource metadata revisions."""
        result = self._call(
            RESOURCE_HISTORY_LIST_OPERATION, project_id, resource_id, limit=limit, cursor=cursor
        )
        return cast("ResourceHistoryPage", result)

    def get_resource_history_snapshot(
        self, project_id: str, resource_id: str, oid: str
    ) -> ResourceHistorySnapshot:
        """Read saved resource metadata at a revision."""
        result = self._call(RESOURCE_HISTORY_SNAPSHOT_OPERATION, project_id, resource_id, oid=oid)
        return cast("ResourceHistorySnapshot", result)

    def restore_resource_history_snapshot(
        self, project_id: str, resource_id: str, oid: str
    ) -> ResourceHistoryRestoreResult:
        """Restore saved Resource metadata as a new commit."""
        result = self._call(RESOURCE_HISTORY_RESTORE_OPERATION, project_id, resource_id, oid=oid)
        return cast("ResourceHistoryRestoreResult", result)

    def list_resources(self, project_id: str) -> list[ResourceRecord]:
        """List a project's resources and their asset metadata."""
        return cast("list[ResourceRecord]", self._call(RESOURCES_OPERATION, project_id))

    def search_resources(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchResource]:
        """Search a project's resource metadata in relevance order."""
        return cast(
            "list[SearchResource]",
            self._call(RESOURCE_SEARCH_OPERATION, project_id, q, limit=limit, offset=offset),
        )

    def search_pdf_pages(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchPdfMatch]:
        """Search saved extracted and translated PDF text by page, in relevance order."""
        return cast(
            "list[SearchPdfMatch]",
            self._call("search_pdf_pages", project_id, q, limit=limit, offset=offset),
        )

    def get_resource(self, project_id: str, resource_id: str) -> ResourceRecord:
        """Fetch a resource and its asset metadata, scoped to its project."""
        return cast(
            "ResourceRecord", self._call(RESOURCE_OPERATION, project_id, resource_id)
        )

    def create_resource(self, project_id: str, resource: NewResource) -> ResourceRecord:
        """Create a resource and return its record."""
        return cast(
            "ResourceRecord", self._call(RESOURCE_CREATE_OPERATION, project_id, **resource)
        )

    def update_resource(
        self, project_id: str, resource_id: str, update: ResourceUpdate
    ) -> ResourceRecord:
        """Update a resource, retaining fields and metadata names left out."""
        return cast(
            "ResourceRecord",
            self._call(RESOURCE_UPDATE_OPERATION, project_id, resource_id, **update),
        )

    def delete_resource(self, project_id: str, resource_id: str) -> ResourceRecord:
        """Delete a resource and its links, retaining stored copies of its files."""
        return cast(
            "ResourceRecord", self._call(RESOURCE_DELETE_OPERATION, project_id, resource_id)
        )

    def list_resource_backlinks(
        self, project_id: str, resource_id: str, *, include_deleted: bool = False
    ) -> list[Link]:
        """List links and attachments to a resource, newest first."""
        return cast(
            "list[Link]",
            self._call(
                RESOURCE_BACKLINKS_OPERATION,
                project_id,
                resource_id,
                include_deleted=include_deleted,
            ),
        )

    def list_card_resources(
        self, project_id: str, card_id: str
    ) -> list[ResourceRecord]:
        """List the resources attached to a live card."""
        return cast(
            "list[ResourceRecord]",
            self._call("list_card_resources", project_id, card_id),
        )

    def attach_card_resource(
        self, project_id: str, card_id: str, resource_id: str
    ) -> list[ResourceRecord]:
        """Attach a project resource and return the card's current attachments."""
        return cast(
            "list[ResourceRecord]",
            self._call("attach_card_resource", project_id, card_id, resource_id),
        )

    def detach_card_resource(
        self, project_id: str, card_id: str, resource_id: str
    ) -> list[ResourceRecord]:
        """Detach a resource, keeping it in the project, and return the remaining attachments."""
        return cast(
            "list[ResourceRecord]",
            self._call("detach_card_resource", project_id, card_id, resource_id),
        )

    def list_storage_locations(self, project_id: str) -> list[StorageLocationRecord]:
        """List a project's storage declarations, most recently updated first."""
        return cast(
            "list[StorageLocationRecord]", self._call("list_storage_locations", project_id)
        )

    def get_storage_location(self, project_id: str, location_id: str) -> StorageLocationRecord:
        """Read a storage declaration and its device binding status."""
        location = cast(
            "StorageLocationRecord", self._call("get_storage_location", location_id)
        )
        if location["project_id"] != project_id:
            raise NotFoundError(404, "not_found", "Location not found in this project")
        return location

    def create_local_storage_location(
        self, project_id: str, *, name: str
    ) -> StorageLocationRecord:
        """Create a location backed by the workspace's local asset store."""
        return cast(
            "StorageLocationRecord", self._call("create_local_storage_location", project_id, name)
        )

    def rename_storage_location(
        self, project_id: str, location_id: str, *, name: str
    ) -> StorageLocationRecord:
        """Change the display name and return the updated declaration."""
        self.get_storage_location(project_id, location_id)
        return cast(
            "StorageLocationRecord", self._call("rename_storage_location", location_id, name)
        )

    def delete_storage_location(self, project_id: str, location_id: str) -> str:
        """Remove an unused storage declaration and return its ID."""
        self.get_storage_location(project_id, location_id)
        return cast("str", self._call("delete_storage_location", location_id))

    def import_asset_file(
        self,
        project_id: str,
        card_id: str,
        source: str | PathLike[str],
        *,
        location_id: str | None = None,
    ) -> AssetImport:
        """Import and attach a local file, using the only local location by default."""
        path = _source_path(source)
        if location_id is None:
            location_id = _select_asset_location(
                location["location_id"]
                for location in self.list_storage_locations(project_id)
                if location["provider"] == "local_directory"
            )
        return cast(
            "AssetImport",
            self._call("import_asset_file", project_id, card_id, location_id, path),
        )

    def download_asset(
        self,
        resource_id: str,
        asset_id: str,
        destination: BinaryIO,
        *,
        placement_id: str | None = None,
    ) -> int:
        """Write a verified asset's plaintext bytes to an open binary file.

        Selects the first stored placement by default. Returns the number of
        bytes written. If copying to the destination fails, discard any bytes
        already written to it.
        """
        with TemporaryDirectory(prefix="holder-asset-") as directory:
            path = Path(directory) / "verified-asset"
            self._retrieve_asset_file(resource_id, asset_id, path, placement_id)
            with path.open("rb") as source:
                chunks = iter(lambda: source.read(64 * 1024), b"")
                return write_asset_chunks(chunks, destination)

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
        with TemporaryDirectory(prefix=".holder-asset-", dir=destination.parent) as directory:
            staged = Path(directory).absolute() / "verified-asset"
            self._retrieve_asset_file(resource_id, asset_id, staged, placement_id)
            staged.replace(destination)
        return destination

    def _retrieve_asset_file(
        self, resource_id: str, asset_id: str, path: Path, placement_id: str | None
    ) -> None:
        self._call("retrieve_asset_file", resource_id, asset_id, placement_id or None, str(path))

    def create_plain_project(self, *, name: str) -> ProjectRecord:
        """Create a project whose files are stored without encryption."""
        return cast("ProjectRecord", self._call("create_project", name))

    def restore_recovery_snapshot(self, snapshot: str, *, name: str) -> Project:
        """Restore core's recovery snapshot lines into a new unencrypted project.

        Returns the new project. Core assigns new IDs and remaps internal links,
        people, claims and ancestry. The lines declare linked and cited resources and
        their placements. Asset bytes stay in their original storage locations.
        """
        record = cast(
            "ProjectRecord", self._call("restore_recovery_snapshot", snapshot, name=name)
        )
        return self._restored_project(record)

    def restore_recovery_bundle(
        self, source: str | PathLike[str], *, name: str
    ) -> Project:
        """Restore a recovery ZIP into a new plain project with local asset placements.

        Returns the new project.
        """
        self._native_operation("restore_recovery_snapshot_file")
        with _extract_recovery_bundle(source) as (snapshot, directory):
            return self._restore_recovery_snapshot_file(
                fspath(snapshot), name=name, asset_directory=fspath(directory)
            )

    def _restore_recovery_snapshot_file(
        self, path: str, *, name: str, asset_directory: str | None = None
    ) -> Project:
        record = cast(
            "ProjectRecord",
            self._call(
                "restore_recovery_snapshot_file", path, name=name, asset_directory=asset_directory
            ),
        )
        return self._restored_project(record)

    def _restored_project(self, record: ProjectRecord) -> Project:
        data = parse_workspace_response(HTTPProject.from_dict, record)
        return Project._from(self._objects, data)

    def list_trash(
        self, project_id: str, *, type: str | None = None
    ) -> list[TrashItemRecord]:
        """List detached Trash records, optionally filtered by item type."""
        return cast(
            "list[TrashItemRecord]", self._call("list_trash", project_id, type=type)
        )

    def delete_trash_item(
        self, project_id: str, item_id: str, *, type: TrashItemType
    ) -> TrashDeleteResult:
        """Permanently remove a trashed item. Old card revisions remain in Git."""
        return cast(
            "TrashDeleteResult",
            self._call("delete_trash_item", project_id, item_id, type=type),
        )

    def list_project_tags(self, project_id: str) -> list[TagCount]:
        """List project tags and their live card counts."""
        return cast("list[TagCount]", self._call("list_project_tag_counts", project_id))

    def list_link_kinds(self) -> list[LinkKindLabels]:
        """List Holder's known link kinds and their forward and reverse labels."""
        return cast("list[LinkKindLabels]", self._call("list_link_kinds"))

    def list_milestones_by_day(
        self, project_id: str, first_day: str, last_day: str, *, role: str | None = None
    ) -> list[Milestone]:
        """List milestones with a calendar day in the inclusive range."""
        return cast(
            "list[Milestone]",
            self._call(
                MILESTONES_BY_DAY_OPERATION, project_id, first_day, last_day, role=role
            ),
        )

    def list_milestones_by_instant(
        self,
        project_id: str,
        first_instant: int,
        last_instant: int,
        *,
        role: str | None = None,
    ) -> list[Milestone]:
        """List milestones with a Unix timestamp in the inclusive range."""
        return cast(
            "list[Milestone]",
            self._call(
                MILESTONES_BY_INSTANT_OPERATION,
                project_id,
                first_instant,
                last_instant,
                role=role,
            ),
        )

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
        return cast(
            "Calendar",
            self._call(
                CALENDAR_OPERATION,
                project_id,
                first_day,
                last_day,
                time_zone=time_zone,
                include_cards=include_cards,
            ),
        )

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

    def _active(self) -> _NativeContext:
        if self._closed or self._context is None:
            raise ClosedError("Use the workspace inside with open_workspace(...)")
        return self._context

    def _native_operation(self, method: str) -> Callable[..., object]:
        operation = getattr(self._active(), method, None)
        if operation is None:
            raise EmbeddedUnavailableError(
                f"This native Holder build does not support {method}."
            )
        return operation

    def _call(self, method: str, *args: object, **kwargs: object) -> object:
        operation = self._native_operation(method)
        try:
            return operation(*args, **kwargs)
        except (self._native_error, ValueError) as error:
            native_status = getattr(error, "native_status", None)
            if native_status is None:
                raise
            status, code = NATIVE_ERRORS.get(
                native_status,
                (400, "invalid_argument")
                if native_status == 4000
                else (500, "internal_error"),
            )
            error_type = NotFoundError if status == 404 else APIError
            raise error_type(status, code, str(error)) from error


class _NativeCardPage(TypedDict):
    cards: list[CardListItem]
    next_cursor: str | None


class _EmbeddedCards:
    def __init__(self, workspace: EmbeddedWorkspace) -> None:
        self._workspace = workspace

    def list_cards(
        self,
        project_id: str,
        *,
        parent: str | None = None,
        tag: str | None = None,
        order: Literal["card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"] = "card_id_asc",
        limit: int = 200,
        cursor: str | None = None,
        include_content: bool = False,
        include_child_count: bool = False,
        card_type: Literal["any", "ai", "thread", "script"] | None = None,
    ) -> Page[CardListItem]:
        native_order = {
            "card_id_asc": "card_id",
            "updated_desc": "updated",
            "sort_key_asc": "sort_key",
            "created_desc": "created",
            "title_asc": "title",
        }
        result = cast(
            _NativeCardPage,
            self._workspace._call(
                "list_cards_page",
                project_id,
                parent_card_id=None if parent == "roots" else parent,
                roots=parent == "roots",
                tag=tag,
                order=native_order[order],
                limit=limit,
                cursor=cursor,
                include_content=include_content,
                include_child_count=include_child_count,
                card_type=card_type,
            ),
        )
        return {"items": result["cards"], "next_cursor": result["next_cursor"]}

    def search_cards(
        self, project_id: str, q: str, *, limit: int = 20, offset: int = 0
    ) -> list[SearchCard]:
        return cast(
            "list[SearchCard]",
            self._workspace._call(
                CARD_SEARCH_OPERATION, project_id, q, limit=limit, offset=offset
            ),
        )

    def get_card(self, project_id: str, card_id: str) -> Card:
        return cast("Card", self._workspace._call("get_live_card", project_id, card_id))

    def get_card_metadata(self, project_id: str, card_id: str) -> CardMetadata:
        return cast(
            "CardMetadata",
            self._workspace._call("get_card_metadata", project_id, card_id),
        )

    def get_card_breadcrumbs(
        self, project_id: str, card_id: str
    ) -> list[CardBreadcrumb]:
        return cast(
            "list[CardBreadcrumb]",
            self._workspace._call(CARD_BREADCRUMBS_OPERATION, project_id, card_id),
        )

    def list_card_history(
        self, project_id: str, card_id: str, *, limit: int = 50, cursor: str | None = None
    ) -> CardHistoryPage:
        return cast(
            "CardHistoryPage",
            self._workspace._call(CARD_LIST_OPERATION, project_id, card_id, limit=limit, cursor=cursor),
        )

    def get_card_history_snapshot(
        self, project_id: str, card_id: str, oid: str
    ) -> CardHistorySnapshot:
        return cast(
            "CardHistorySnapshot",
            self._workspace._call(CARD_SNAPSHOT_OPERATION, project_id, card_id, oid),
        )

    def compare_card_history(
        self,
        project_id: str,
        card_id: str,
        to_oid: str,
        *,
        from_oid: str | None = None,
        mode: Literal["since", "change"] = "since",
    ) -> CardHistoryComparison:
        return cast(
            "CardHistoryComparison",
            self._workspace._call(
                CARD_COMPARE_OPERATION, project_id, card_id, to_oid, from_oid=from_oid, mode=mode
            ),
        )

    def restore_card_history_snapshot(
        self, project_id: str, card_id: str, oid: str
    ) -> CardHistoryRestoreResult:
        return cast(
            "CardHistoryRestoreResult",
            self._workspace._call(CARD_HISTORY_RESTORE_OPERATION, project_id, card_id, oid),
        )

    def resolve_card_reference(
        self, request: CardReferenceResolveRequest
    ) -> CardReferenceResolveData:
        return cast(
            "CardReferenceResolveData",
            self._workspace._call("resolve_card_reference", **request),
        )

    def create_card(self, project_id: str, card: NewCard) -> Card:
        return cast(
            "Card", self._workspace._call("create_card_record", project_id, **card)
        )

    def update_card(self, project_id: str, card_id: str, update: CardUpdate) -> Card:
        return cast(
            "Card", self._workspace._call("patch_card", project_id, card_id, **update)
        )

    def move_card(self, project_id: str, card_id: str, move: CardMove) -> Card:
        return cast(
            "Card",
            self._workspace._call("move_card_record", project_id, card_id, **move),
        )

    def trash_card(
        self,
        project_id: str,
        card_id: str,
        *,
        children: Literal["promote", "trash_subtree"] = "promote",
    ) -> Card:
        return cast(
            "Card",
            self._workspace._call(
                "trash_card_record", project_id, card_id, children=children
            ),
        )

    def restore_card(self, project_id: str, card_id: str) -> Card:
        return cast(
            "Card", self._workspace._call("restore_card_record", project_id, card_id)
        )

    def add_card_tag(self, project_id: str, card_id: str, tag: str) -> Card:
        return cast(
            "Card", self._workspace._call(CARD_TAG_ADD_OPERATION, project_id, card_id, tag)
        )

    def remove_card_tag(self, project_id: str, card_id: str, tag: str) -> Card:
        return cast(
            "Card", self._workspace._call(CARD_TAG_REMOVE_OPERATION, project_id, card_id, tag)
        )

    def list_card_links(
        self, project_id: str, card_id: str, *, include_deleted: bool = False
    ) -> list[Link]:
        return cast(
            "list[Link]",
            self._workspace._call(
                "list_links", project_id, card_id, include_deleted=include_deleted
            ),
        )

    def list_card_backlinks(
        self,
        project_id: str,
        card_id: str,
        *,
        scope: Literal["local", "external", "all_available"] = "local",
        include_deleted: bool = False,
    ) -> list[Link]:
        return cast(
            "list[Link]",
            self._workspace._call(
                CARD_BACKLINKS_OPERATION,
                project_id,
                card_id,
                scope=scope,
                include_deleted=include_deleted,
            ),
        )

    def add_card_link(self, project_id: str, card_id: str, link: NewLink) -> Link:
        return cast(
            "Link", self._workspace._call(CARD_LINK_ADD_OPERATION, project_id, card_id, **link)
        )

    def remove_card_link(
        self,
        project_id: str,
        card_id: str,
        target_type: LinkTargetType,
        target_id: str,
        *,
        kind: str = "ref",
        target_project_id: str | None = None,
    ) -> list[Link]:
        return cast(
            "list[Link]",
            self._workspace._call(
                CARD_LINK_REMOVE_OPERATION,
                project_id,
                card_id,
                target_type,
                target_id,
                kind=kind,
                target_project_id=target_project_id,
            ),
        )

    def list_card_milestones(self, project_id: str, card_id: str) -> list[Milestone]:
        return cast(
            "list[Milestone]",
            self._workspace._call("list_milestones", project_id, card_id),
        )

    def add_card_milestone(
        self, project_id: str, card_id: str, milestone: NewMilestone
    ) -> Milestone:
        return cast(
            "Milestone",
            self._workspace._call("add_milestone", project_id, card_id, **milestone),
        )

    def update_card_milestone(
        self, project_id: str, card_id: str, milestone_id: str, update: MilestoneUpdate
    ) -> Milestone:
        return cast(
            "Milestone",
            self._workspace._call(
                "update_milestone", project_id, card_id, milestone_id, update
            ),
        )

    def remove_card_milestone(
        self, project_id: str, card_id: str, milestone_id: str
    ) -> list[Milestone]:
        return cast(
            "list[Milestone]",
            self._workspace._call(
                "remove_milestone", project_id, card_id, milestone_id
            ),
        )


def open_workspace(data_dir: str | PathLike[str]) -> EmbeddedWorkspace:
    """Open a private data directory in-process. Use as a context manager."""

    return EmbeddedWorkspace(data_dir)
