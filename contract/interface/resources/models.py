"""Resources: the things a project keeps besides cards, such as websites, books and files, and the copies of
their files."""

from typing import Annotated, Literal

import authoring
from authoring import MISSING, Field, Input, Int64, Linkable, Record, ResourceField, Searchable, Timestamp, Versioned

from ..projects.ids import ProjectId

type ResourceId = Annotated[str, Field(min_length=4)]
"""A resource's ID, unique on this device: ASCII letters, digits, - and _. Holder makes a UUID."""

type ResourceType = Annotated[str, Field(min_length=1)]
"""What kind of thing a resource is, such as website or book. Types are free-form."""

type ResourceMetadata = dict[str, list[str]]
"""What is known about a resource: each name, such as identifier or author, with its values in order. A name is
not empty."""


class AssetPlacement(Record):
    """One stored copy of an asset."""

    placement_id: Annotated[str, Field(min_length=1)]
    """The copy's ID."""
    location_id: Annotated[str, Field(min_length=1)]
    """The storage location that holds the copy."""
    encoding: Literal["plain", "holder_asset_v1"]
    """How the copy is stored: as the file is, or encrypted for the project."""
    stored_byte_size: Int64
    """The size of the stored copy, in bytes."""
    created_at: Timestamp
    """When the copy was stored."""


class ResourceAsset(Record):
    """A file that belongs to a resource."""

    asset_id: Annotated[str, Field(min_length=1)]
    """The asset's ID."""
    original_filename: str
    """The file's name when it was imported."""
    media_type: str
    """The file's media type, such as application/pdf."""
    byte_size: Int64
    """The file's size, in bytes."""
    plaintext_sha256: str
    """The SHA-256 of the file's content, in lower-case hex."""
    placements: list[AssetPlacement]
    """The stored copies of the file."""
    created_at: Timestamp
    """When the asset was imported."""
    updated_at: Timestamp
    """When the asset was last changed."""


class Resource(
    authoring.Resource,
    Linkable,
    Searchable,
    Versioned,
    collection="/projects/{project_id}/resources",
    identity="resource_id",
    project_authority=True,
):
    """A resource in a project, with its files."""

    resource_id: Annotated[
        ResourceId,
        ResourceField(create=Input(default=MISSING, doc="The resource's ID, for imports; omit for a new one.")),
    ]
    """The resource's ID."""
    project_id: ProjectId
    """The project the resource belongs to."""
    type: Annotated[ResourceType, ResourceField(create=Input(), update=Input())]
    """What kind of thing the resource is."""
    label: Annotated[str, Field(min_length=1), ResourceField(create=Input(), update=Input())]
    """The resource's name."""
    metadata: Annotated[
        ResourceMetadata,
        ResourceField(
            create=Input(
                default=MISSING,
                doc="What is known about the resource; omit for nothing. A name without values is left out.",
            ),
            update=Input(
                doc="Names whose values change: each name's values replace its old ones, an empty list removes the "
                "name, and\nnames left out are kept.",
            ),
        ),
    ]
    """What is known about the resource, by name."""
    assets: list[ResourceAsset]
    """The resource's files."""
    created_at: Annotated[
        Timestamp,
        ResourceField(create=Input(default=MISSING, doc="When the resource was made, for imports; omit for now.")),
    ]
    """When the resource was made."""
    updated_at: Annotated[
        Timestamp,
        ResourceField(
            create=Input(default=MISSING, doc="When the resource was last changed, for imports; omit for when it was made."),
            update=Input(doc="When the resource was changed, for imports; omit for now."),
        ),
    ]
    """When the resource was last changed."""


NewResource = Resource.create_record("NewResource", doc="A resource to make.")
ResourceUpdate = Resource.update_record("ResourceUpdate", doc="A change to a resource. Each field left out keeps its value.")


class AssetImportRequest(Record):
    """A local file to import into a project resource and attach to a card."""

    project_id: ProjectId
    """The project that will own the asset."""
    card_id: str
    """The card to attach the imported resource to."""
    location_id: str
    """The storage location to receive the asset."""
    source_path: str
    """A local readable regular file; its path is never saved in project metadata."""


class AssetImport(Record):
    """What importing a local file made or reused."""

    resource_id: ResourceId
    """The resource holding the file: a new one, or the one already holding the same bytes."""
    asset_id: Annotated[str, Field(min_length=1)]
    """The asset holding the file's bytes."""
    duplicate_reused: bool
    """Whether the project already held the same bytes, so nothing new was stored."""
    link_created: bool
    """Whether an attachment link from the card was made; false when it already existed."""


class AssetFile(Record):
    """A file an asset's bytes were written to."""

    path: str
    """The local file written."""
    original_filename: str
    """The file's name when it was imported."""
    media_type: str
    """The file's media type."""
    byte_size: Int64
    """The file's size in bytes."""


class AssetImportJob(Record):
    """The current state of an asset import job, held in daemon memory."""

    job_id: str
    """The job's ID."""
    status: Literal["queued", "staging", "storing", "committing", "completed", "failed"]
    """The import stage."""
    resource_id: str | None
    """The resource created or reused, when known."""
    asset_id: str | None
    """The asset created or reused, when known."""
    duplicate_reused: bool
    """Whether an existing asset was reused."""
    link_created: bool
    """Whether an attachment link was made."""
    error: str | None
    """The failure message, when the job failed."""
