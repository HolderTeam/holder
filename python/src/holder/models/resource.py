"""Project resources, card attachments, and downloadable assets."""

from __future__ import annotations

import os
from dataclasses import dataclass, field, fields
from pathlib import Path
from typing import TYPE_CHECKING, Any, Self, override

from .._workspace_adapters import (
    ResourceCreateBody,
    ResourceUpdateBody,
    read_card_attachments,
    read_resource,
    read_resource_backlinks,
    read_resources,
    write_card_attach,
    write_card_detach,
    write_resource_create,
    write_resource_delete,
    write_resource_update,
)
from ..collections import Collection
from ..exceptions import ProtocolError
from ..generated.models import ResourceMetadata
from ..generated.types import UNSET, Unset
from .history import ResourceHistoryCollection
from .link import CardLink
from .search import ResourceSearchCollection, validate_search_query

if TYPE_CHECKING:
    from .card import Card
    from .project import Project


def _metadata(values: dict[str, list[str]]) -> ResourceMetadata:
    if not isinstance(values, dict) or any(
        not isinstance(key, str)
        or not isinstance(items, list)
        or any(not isinstance(item, str) for item in items)
        for key, items in values.items()
    ):
        raise TypeError("metadata must map strings to lists of strings")
    if "" in values:
        raise ValueError("a metadata name must not be empty")
    result = ResourceMetadata()
    result.additional_properties = {key: list(items) for key, items in values.items()}
    return result


@dataclass(frozen=True)
class AssetPlacement:
    id: str
    location_id: str
    encoding: str
    stored_byte_size: int
    created_at: int


@dataclass(frozen=True, eq=False)
class Asset:
    id: str
    resource_id: str
    filename: str
    media_type: str
    byte_size: int
    sha256: str
    placements: tuple[AssetPlacement, ...]
    created_at: int
    updated_at: int
    _project: Project = field(repr=False, compare=False)

    def download_to(
        self, path: str | os.PathLike[str], *, placement: AssetPlacement | None = None
    ) -> Path:
        """Stream verified content to a file, replacing it only on success."""
        if placement is not None and placement not in self.placements:
            raise ValueError("placement must belong to this asset")
        return self._project._holder.download_asset_to(
            self.resource_id,
            self.id,
            path,
            placement_id=placement.id if placement is not None else None,
        )


@dataclass(frozen=True, eq=False)
class Resource:
    id: str
    project_id: str
    type: str
    label: str
    metadata: dict[str, list[str]]
    assets: tuple[Asset, ...]
    created_at: int
    updated_at: int
    _project: Project = field(repr=False, compare=False)

    @classmethod
    def _from(cls, project: Project, row: Any) -> Self:
        if row.project_id != project.id:
            raise ProtocolError("Resource belongs to another project")
        return cls(
            id=row.resource_id,
            project_id=row.project_id,
            type=row.type_,
            label=row.label,
            metadata={
                k: list(v) for k, v in row.metadata.additional_properties.items()
            },
            assets=tuple(
                Asset(
                    id=asset.asset_id,
                    resource_id=row.resource_id,
                    filename=asset.original_filename,
                    media_type=asset.media_type,
                    byte_size=asset.byte_size,
                    sha256=asset.plaintext_sha256,
                    placements=tuple(
                        AssetPlacement(
                            p.placement_id,
                            p.location_id,
                            p.encoding.value,
                            p.stored_byte_size,
                            p.created_at,
                        )
                        for p in asset.placements
                    ),
                    created_at=asset.created_at,
                    updated_at=asset.updated_at,
                    _project=project,
                )
                for asset in row.assets
            ),
            created_at=row.created_at,
            updated_at=row.updated_at,
            _project=project,
        )

    @property
    def backlinks(self) -> ResourceBacklinkCollection:
        """The links to this resource, of every kind, from its project's cards and AI messages."""
        return ResourceBacklinkCollection(self)

    @property
    def history(self) -> ResourceHistoryCollection:
        """Saved descriptive metadata for this resource."""
        return ResourceHistoryCollection(self._project, self.id)

    def refresh(self) -> Self:
        self._replace(self._project.resources.get(self.id))
        return self

    def update(
        self,
        *,
        type: str | Unset = UNSET,
        label: str | Unset = UNSET,
        metadata: dict[str, list[str]] | Unset = UNSET,
    ) -> Self:
        """Change the fields given; in metadata, each name given replaces its values, and an empty list
        removes it."""
        if all(isinstance(x, Unset) for x in (type, label, metadata)):
            raise TypeError("Supply type, label, or metadata")
        for name, value in (("type", type), ("label", label)):
            if not isinstance(value, (str, Unset)):
                raise TypeError(f"{name} must be a string")
        values = UNSET if isinstance(metadata, Unset) else _metadata(metadata)
        row = write_resource_update(
            self._project._holder._call,
            self.project_id,
            self.id,
            ResourceUpdateBody(type_=type, label=label, metadata=values),
        )
        self._replace(Resource._from(self._project, row))
        return self

    def _replace(self, fresh: Resource) -> None:
        for item in fields(self):
            if item.name != "_project":
                object.__setattr__(self, item.name, getattr(fresh, item.name))

    def delete(self) -> None:
        """Remove the resource and its card links; stored file bytes may remain."""
        write_resource_delete(self._project._holder._call, self.project_id, self.id)


class ResourceCollection(Collection[Resource]):
    def __init__(self, project: Project) -> None:
        self._project = project
        super().__init__(project._holder)

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(self._project)

    @override
    def _fetch_page(self) -> tuple[list[Resource], None]:
        data = read_resources(self._holder._call, self._project.id)
        return [Resource._from(self._project, row) for row in data], None

    def history(self, resource_id: str) -> ResourceHistoryCollection:
        """Read metadata history by ID, including for a deleted resource."""
        return ResourceHistoryCollection(self._project, resource_id)

    def search(self, query: str) -> ResourceSearchCollection:
        """Search this project's resource labels, types, and metadata with an FTS5 query."""
        validate_search_query(query)
        return ResourceSearchCollection(self._project, query)

    def get(self, resource_id: str) -> Resource:
        """Fetch a resource; one in another project is not found."""
        row = read_resource(self._holder._call, self._project.id, resource_id)
        return Resource._from(self._project, row)

    def create(
        self,
        *,
        type: str,
        label: str,
        metadata: dict[str, list[str]] | None = None,
    ) -> Resource:
        if (
            not isinstance(type, str)
            or not type
            or not isinstance(label, str)
            or not label
        ):
            raise ValueError("type and label must be nonempty strings")
        row = write_resource_create(
            self._holder._call,
            self._project.id,
            ResourceCreateBody(
                type_=type,
                label=label,
                metadata=_metadata(metadata) if metadata is not None else UNSET,
            ),
        )
        return Resource._from(self._project, row)


class ResourceBacklinkCollection(Collection["CardLink"]):
    """The links to a resource, newest first; evaluated results stay cached until refresh()."""

    def __init__(self, resource: Resource, *, include_deleted: bool = False) -> None:
        self._resource = resource
        self._include_deleted = include_deleted
        super().__init__(resource._project._holder)

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(
            self._resource,
            include_deleted=query.get("include_deleted", self._include_deleted),
        )

    def including_deleted(self) -> Self:
        """Return a fresh query that includes links from cards and AI messages in the trash."""
        return self._clone({"include_deleted": True})

    @override
    def _fetch_page(self) -> tuple[list[CardLink], None]:
        data = read_resource_backlinks(
            self._holder._call,
            self._resource.project_id,
            self._resource.id,
            include_deleted=self._include_deleted,
        )
        return [CardLink._from(row) for row in data], None


class CardAttachmentCollection(Collection[Resource]):
    """The resources attached to a card, by last change; cached until refresh()."""

    def __init__(self, card: Card) -> None:
        self._card = card
        super().__init__(card._project._holder)

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(self._card)

    @override
    def _fetch_page(self) -> tuple[list[Resource], None]:
        data = read_card_attachments(
            self._holder._call,
            self._card.project_id,
            self._card.id,
        )
        return [Resource._from(self._card._project, row) for row in data], None

    def _id(self, resource: Resource | str) -> str:
        if isinstance(resource, Resource):
            if resource.project_id != self._card.project_id:
                raise ValueError("Resource belongs to another project")
            return resource.id
        if not isinstance(resource, str) or not resource:
            raise ValueError("resource must be a Resource or nonempty ID")
        return resource

    def attach(self, resource: Resource | str) -> None:
        """Attach a project resource; attaching one already attached changes nothing."""
        write_card_attach(
            self._holder._call,
            self._card.project_id,
            self._card.id,
            self._id(resource),
        )
        self.refresh()

    def detach(self, resource: Resource | str) -> None:
        """Detach a resource without deleting it; detaching one not attached changes nothing."""
        write_card_detach(
            self._holder._call,
            self._card.project_id,
            self._card.id,
            self._id(resource),
        )
        self.refresh()
