"""Project recovery snapshots for cards, people and claims.

A recovery snapshot holds a project's live cards with their content, place in the card tree, links,
milestones, people, claims, and portable declarations of linked or cited resources and their locations. It
does not hold asset bytes, which stay in their storage locations; credentials or this device's
bindings to locations; Git history; trashed cards; or AI threads and messages. Restoring makes a new
project from it. Core owns the encoding. Store every line on every page, even pages without cards.
"""

from typing import Annotated, Literal

from authoring import MISSING, Field, Float64, Int32, Int64, Record, Timestamp

from ..cards.models import CardId, CardPrompt
from ..links.models import LinkKind, LinkTargetId, LinkTargetType
from ..locations.models import LocationConfiguration, LocationId, LocationProvider
from ..milestones.models import MilestoneDate, MilestonePerson, MilestoneResolution
from ..projects.ids import ProjectId
from ..projects.models import PrivacyMode, Project, ProjectName
from ..resources.models import ResourceId, ResourceMetadata, ResourceType


class RecoverySnapshotLink(Record):
    """A card's link, as a snapshot holds it."""

    target_type: LinkTargetType
    """Restore keeps links to cards, resources and people in the snapshot, and explicit external card links."""
    target_id: LinkTargetId
    """What the link points at, by its ID when the snapshot was read."""
    target_project_id: ProjectId | MISSING = MISSING
    """For a card in another project, that project; restore keeps such a link as it is."""
    kind: LinkKind
    """What the link means."""
    label: str | None
    """The link's label; null when it has none."""


class RecoverySnapshotMilestone(Record):
    """A card's milestone, as a snapshot holds it."""

    dates: list[MilestoneDate]
    """The milestone's dates."""
    kind: str | None
    """What the milestone is; null when unset."""
    description: str | None
    """More about the milestone; null when unset."""
    people: list[MilestonePerson]
    """People with roles on this milestone. Restore remaps them with the project's other identity references."""
    resolution: MilestoneResolution
    """The recorded outcome. Milestones from snapshots before version 4 are outstanding."""


class RecoverySnapshotPlacement(Record):
    """Where a stored copy of an asset's bytes is, so a restored resource can still be read."""

    placement_id: Annotated[str, Field(min_length=1)]
    """The placement's ID when the snapshot was read; restore gives it a new one."""
    location_id: LocationId
    """The storage location holding the copy, one of the snapshot card's locations."""
    object_key: Annotated[str, Field(min_length=1)]
    """The copy's key within its storage location."""
    encoding: Literal["plain", "holder_asset_v1"]
    """How the copy's bytes are stored."""
    stored_byte_size: Int64
    """The stored copy's size in bytes."""
    stored_sha256: Annotated[str, Field(min_length=1)]
    """The SHA-256 of the stored copy's bytes, as hex."""
    created_at: Timestamp
    """When the copy was stored."""


class RecoverySnapshotAsset(Record):
    """A file kept for a resource, as a snapshot holds it."""

    asset_id: Annotated[str, Field(min_length=1)]
    """The asset's ID when the snapshot was read; restore gives it a new one."""
    original_filename: str
    """The file's name when it was imported."""
    media_type: str
    """The file's media type."""
    byte_size: Int64
    """The file's size in bytes."""
    plaintext_sha256: str
    """The SHA-256 of the file's bytes, as hex."""
    placements: list[RecoverySnapshotPlacement]
    """Where stored copies of the file are."""
    created_at: Timestamp
    """When the asset was imported."""
    updated_at: Timestamp
    """When the asset last changed."""


class RecoverySnapshotResource(Record):
    """A resource a card links to, as a snapshot holds it."""

    resource_id: ResourceId
    """The resource's ID when the snapshot was read; restore gives it a new one and updates links and
    holder://resource/ references in content to it."""
    type: ResourceType
    """What kind of thing the resource is."""
    label: str
    """The resource's label."""
    metadata: ResourceMetadata
    """The resource's metadata."""
    assets: list[RecoverySnapshotAsset]
    """The files kept for the resource."""
    created_at: Timestamp
    """When the resource was made."""
    updated_at: Timestamp
    """When the resource last changed."""


class RecoverySnapshotLocation(Record):
    """A storage location a card's resources use, as a snapshot holds it: its portable declaration only."""

    location_id: LocationId
    """The location's ID when the snapshot was read; restore gives it a new one."""
    name: Annotated[str, Field(min_length=1)]
    """Display name."""
    provider: LocationProvider
    """Storage provider kind."""
    configuration: LocationConfiguration
    """Portable non-secret provider configuration."""
    created_at: Timestamp
    """When the declaration was made."""
    updated_at: Timestamp
    """When the declaration last changed."""


class RecoverySnapshotCard(Record):
    """A card, as a snapshot holds it."""

    card_id: CardId
    """The card's ID when the snapshot was read. Restore gives every card a new ID and uses this one only to
    keep links and the card tree between the cards it restores."""
    project_id: ProjectId
    """The project the card was read from."""
    project_name: ProjectName
    """That project's name."""
    privacy_mode: PrivacyMode
    """That project's privacy mode."""
    title: str
    """The card's title."""
    content: str
    """The card's body."""
    tags: list[str]
    """The tags kept with the card, normalized. Tags written in its content are not listed."""
    card_type: str | None
    """What kind of card this is, such as ai or thread; null for a plain card. Snapshots before version 5 hold
    only plain cards."""
    prompted: CardPrompt | None
    """What an AI card was asked and how that ended; null for other cards."""
    parent_card_id: CardId | None
    """The card's parent; null for a root card. Restore keeps a parent it also restores, and otherwise makes
    the card a root."""
    sort_key: Float64
    """The card's place among its siblings; lower comes first."""
    created_at: Timestamp
    """When the card was created."""
    updated_at: Timestamp
    """When the card was last changed."""
    links: list[RecoverySnapshotLink]
    """The card's outgoing links."""
    milestones: list[RecoverySnapshotMilestone]
    """The card's milestones."""
    resources: list[RecoverySnapshotResource]
    """The resources the card links to."""
    locations: list[RecoverySnapshotLocation]
    """The storage locations those resources' assets are placed in."""
    written_by_ai: bool
    """Whether the saved title and body are credited to an assistant."""


class RecoverySnapshotPage(Record):
    """One page of a project's recovery snapshot."""

    cards: list[RecoverySnapshotCard]
    """Card previews in this page, most recently updated first. A page may contain only people or claims."""
    lines: list[str]
    """All records in Core's encoding. Store every line, including those without a card preview."""
    next_cursor: str | None
    """Pass back to read the next page; null on the last page."""
    commit: str | None
    """The project's last commit when this page was read. Everything on this page and the ones before it is in
    its history. Null if something wasn't committed."""
    synced_commit: str | None
    """The last commit of the project that its remote had too, when this page was read. Null if it never synced."""


class BackupRestore(Record):
    """A device's backup of one project, to bring back."""

    project_name: ProjectName
    """The project's name when the backup was made."""
    privacy_mode: PrivacyMode
    """Its privacy mode."""
    is_home: bool
    """Whether it was that device's Home."""
    snapshot: Annotated[str, Field(min_length=1)]
    """All lines from read_recovery_snapshot, separated by newlines. It may have been cut short."""
    commit: str | None
    """The commit of the last page in the backup."""
    synced_commit: str | None
    """The synced_commit of the first page in the backup."""
    commit_message: Annotated[str, Field(min_length=1)]
    """The message of the commit that adds the restored cards."""


class RestoredBackup(Record):
    """What restoring a backup did."""

    project: Project
    """Where the backup's cards are."""
    added_cards: Int32
    """How many cards were added. Zero if everything in the backup was here."""
    cards_in_trash: Int32
    """How many of the backup's cards are in the Trash here, where they stay."""


class RecoverySnapshotRestore(Record):
    """A snapshot to restore into a new project."""

    project_name: ProjectName
    """The new project's name."""
    privacy_mode: PrivacyMode
    """The new project's privacy mode."""
    snapshot: str
    """All lines from read_recovery_snapshot, separated by newlines."""
    commit_message: Annotated[str, Field(min_length=1)]
    """The message of the commit that adds the restored cards."""
