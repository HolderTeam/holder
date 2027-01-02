"""Generated from the Holder contract. Run make -C contract update."""

from typing import Literal, NotRequired, Protocol, TypedDict

ProjectId = str
ProjectName = str
GitRemoteUrl = str
PrivacyMode = Literal["encrypted_git", "plain"]
CardId = str
CardRevision = str
Tag = str
TrashItemType = Literal["card", "ai_message"]
LinkKind = str
LinkTargetType = Literal["card", "ai_message", "ai_thread", "resource", "identity"]
LinkTargetId = str
IdentityId = str
MilestoneId = str
MilestoneRole = str
Day = str
DateTime = str
MilestoneText = str
ResourceId = str
ResourceType = str
ResourceMetadata = dict[str, list[str]]
LocationId = str
LocationProvider = Literal["local_directory", "s3_compatible", "google-drive"]
LocationConfiguration = dict[str, str]
RevisionRef = str
HistoryObjectKind = Literal["card", "resource", "location", "ai_data", "project_settings", "unknown"]
ProjectListOrder = Literal["updated_at_desc", "updated_at_asc", "created_at_desc", "created_at_asc", "name_desc", "name_asc"] | None


class CardMetadata(TypedDict):
    """Everything about a card except its content."""

    card_id: CardId
    project_id: ProjectId
    title: str
    rel_path: str
    parent_card_id: CardId | None
    sort_key: float
    created_at: int
    updated_at: int
    deleted_at: int | None
    card_type: str | None


class CardBreadcrumb(TypedDict):
    """One project or live card in a card's path from its project root."""

    kind: Literal["project", "card"]
    id: str
    title: str


class TagOccurrence(TypedDict):
    """A tag written in a card's content."""

    tag: str
    byte_start: int
    byte_end: int


class CardPrompt(TypedDict):
    """
    What an AI card was asked, what answered, and how that ended. The answer is the
    card's content.
    """

    prompt: str
    provider: str | None
    model: str | None
    outcome: str | None
    failure: str | None
    proposal: str | None


class CardListItem(CardMetadata):
    """A card in a listing."""

    child_count: NotRequired[int]
    content: NotRequired[str]
    revision: NotRequired[CardRevision]
    prompted: NotRequired[CardPrompt]


class Card(CardMetadata):
    """A card, with its content and tags."""

    content: str
    revision: CardRevision
    tags: list[str]
    tag_occurrences: list[TagOccurrence]
    removable_tags: list[str]
    prompted: CardPrompt | None
    written_by_ai: bool


class NewCard(TypedDict):
    """A card to create."""

    title: str
    content: NotRequired[str]
    parent_card_id: NotRequired[CardId | None]
    sort_key: NotRequired[float]
    created_at: NotRequired[int]
    updated_at: NotRequired[int]
    written_by_ai: NotRequired[bool]
    card_type: NotRequired[Literal["plain", "script"]]


class CardUpdate(TypedDict):
    """Changes to a card. Each field left out keeps its value."""

    title: NotRequired[str]
    content: NotRequired[str]
    parent_card_id: NotRequired[CardId | None]
    sort_key: NotRequired[float]
    updated_at: NotRequired[int]
    base_revision: NotRequired[CardRevision]
    overwrite: NotRequired[bool]


class CardMove(TypedDict):
    """Where to move a card, relative to another card or among its siblings."""

    intent: Literal["into", "before", "after", "left", "right", "to_start", "to_end", "up_level"]
    target_card_id: NotRequired[CardId]
    parent_card_id: NotRequired[CardId | None]


class Page[T](TypedDict):
    """One page of a listing."""

    items: list[T]
    next_cursor: str | None


class Project(TypedDict):
    """A project on this device."""

    project_id: ProjectId
    name: ProjectName
    root_path: str
    git_remote_url: GitRemoteUrl | None
    git_provider: str | None
    privacy_mode: PrivacyMode
    project_key_id: str | None
    created_at: int
    updated_at: int
    is_home: bool
    can_be_shared: bool


class ProjectUpdate(TypedDict):
    """A change to a project's settings. Each field left out keeps its value."""

    name: NotRequired[ProjectName]
    git_remote_url: NotRequired[GitRemoteUrl | None]
    git_provider: NotRequired[str | None]


class TrashItem(TypedDict):
    """A trashed card or AI message."""

    type: TrashItemType
    project_id: str
    card_id: str | None
    message_id: str | None
    thread_id: str | None
    title: str | None
    role: str | None
    deleted_at: int
    created_at: int | None
    rel_path: str | None


class TrashDeleteResult(TypedDict):
    """The ID of a permanently removed item."""

    card_id: str | None
    message_id: str | None


class TagCount(TypedDict):
    """A tag and how many of a project's live cards carry it."""

    tag: Tag
    card_count: int


class CardReferenceResolveRequest(TypedDict):
    """A reference to resolve among one project's cards."""

    project_id: ProjectId
    reference: str
    scope: Literal["live", "trashed", "either"]


class CardReferenceCandidate(TypedDict):
    """A card that matches a reference."""

    card_id: CardId
    title: str
    deleted_at: int | None


class CardReferenceResolveData(TypedDict):
    """A resolved, ambiguous, or absent card reference."""

    status: Literal["resolved", "ambiguous", "not_found"]
    match_kind: NotRequired[str]
    card: NotRequired[CardReferenceCandidate]
    candidates: NotRequired[list[CardReferenceCandidate]]


class SearchCard(TypedDict):
    """A card matching a full-text query."""

    card_id: str
    title: str
    updated_at: int
    created_at: int
    snippet: str
    rank: float
    card_type: str | None


class SearchPdfPage(TypedDict):
    """The location of a match in an attached PDF."""

    asset_id: str
    filename: str
    page_number: int


class SearchTextRange(TypedDict):
    """A matched range in plain UTF-8 text."""

    start_byte: int
    end_byte: int


class SearchPdfMatch(TypedDict):
    """A page matching either saved extracted text or a saved translation."""

    resource_id: str
    label: str
    snippet: str
    rank: float
    pdf_page: SearchPdfPage
    extraction_id: str
    page_text_sha256: str
    translation_id: NotRequired[str | None]
    attachment_sha256: NotRequired[str | None]
    snippet_ranges: list[SearchTextRange]
    page_match_ranges: list[SearchTextRange]


class SearchResource(TypedDict):
    """A resource matching a full-text query."""

    resource_id: str
    label: str
    snippet: str
    rank: float


class Link(TypedDict):
    """
    A link from a card, or from an AI message, to something in a project. A link names
    both of its ends in full: each end's project, type and ID.
    """

    source_project_id: ProjectId
    source_type: Literal["card", "ai_message"]
    source_id: str
    target_project_id: ProjectId
    target_type: LinkTargetType
    target_id: LinkTargetId
    kind: LinkKind
    label: str | None
    created_at: int


class NewLink(TypedDict):
    """A link to make from a card. Its source is the card it is made from."""

    target_type: LinkTargetType
    target_id: LinkTargetId
    target_project_id: NotRequired[ProjectId]
    kind: NotRequired[LinkKind]
    label: NotRequired[str | None]
    created_at: NotRequired[int]
    if_absent: NotRequired[bool]


class LinkKindLabels(TypedDict):
    """
    One of the link kinds Holder knows, with how it reads from each end of a link. A
    link's kind is free text; a kind Holder does not know has no labels of its own.
    """

    kind: LinkKind
    forward_label: str
    reverse_label: str


class MilestoneDate(TypedDict):
    """One of a milestone's dates: a role and exactly one of a day or an instant."""

    role: MilestoneRole
    date: NotRequired[Day]
    datetime: NotRequired[DateTime]


class MilestonePerson(TypedDict):
    """One person's role on this particular milestone."""

    identity_id: IdentityId
    role: Literal["participant", "responsible", "promised_to"]


class MilestoneResolution(TypedDict):
    """The current outcome recorded by the user. It neither requires nor supplies a date."""

    outcome: Literal["outstanding", "completed", "cancelled", "skipped"]


class Milestone(TypedDict):
    """
    A milestone on a card: its dates, which may repeat a role or be none, and what it
    is.
    """

    milestone_id: MilestoneId
    project_id: ProjectId
    card_id: CardId
    dates: list[MilestoneDate]
    kind: MilestoneText | None
    description: MilestoneText | None
    created_at: int
    updated_at: int
    people: list[MilestonePerson]
    resolution: MilestoneResolution


class NewMilestone(TypedDict):
    """A milestone to put on a card."""

    dates: list[MilestoneDate]
    kind: NotRequired[MilestoneText | None]
    description: NotRequired[MilestoneText | None]
    people: NotRequired[list[MilestonePerson]]
    resolution: NotRequired[MilestoneResolution]


class MilestoneUpdate(TypedDict):
    """A change to a milestone. Each field left out keeps its value."""

    dates: NotRequired[list[MilestoneDate]]
    kind: NotRequired[MilestoneText | None]
    description: NotRequired[MilestoneText | None]
    people: NotRequired[list[MilestonePerson]]
    resolution: NotRequired[MilestoneResolution]


class CalendarMilestone(Milestone):
    """A milestone on a calendar, with the title of its card."""

    card_title: str


class Calendar(TypedDict):
    """
    What happens in a project over a window of time: its milestones, and the cards made
    and changed.
    """

    milestones: list[CalendarMilestone]
    created_cards: list[CardMetadata]
    updated_cards: list[CardMetadata]


class AssetPlacement(TypedDict):
    """One stored copy of an asset."""

    placement_id: str
    location_id: str
    encoding: Literal["plain", "holder_asset_v1"]
    stored_byte_size: int
    created_at: int


class ResourceAsset(TypedDict):
    """A file that belongs to a resource."""

    asset_id: str
    original_filename: str
    media_type: str
    byte_size: int
    plaintext_sha256: str
    placements: list[AssetPlacement]
    created_at: int
    updated_at: int


class Resource(TypedDict):
    """A resource in a project, with its files."""

    resource_id: ResourceId
    project_id: ProjectId
    type: ResourceType
    label: str
    metadata: ResourceMetadata
    assets: list[ResourceAsset]
    created_at: int
    updated_at: int


class NewResource(TypedDict):
    """A resource to make."""

    resource_id: NotRequired[ResourceId]
    type: ResourceType
    label: str
    metadata: NotRequired[ResourceMetadata]
    created_at: NotRequired[int]
    updated_at: NotRequired[int]


class ResourceUpdate(TypedDict):
    """A change to a resource. Each field left out keeps its value."""

    type: NotRequired[ResourceType]
    label: NotRequired[str]
    metadata: NotRequired[ResourceMetadata]
    updated_at: NotRequired[int]


class AssetImport(TypedDict):
    """What importing a local file made or reused."""

    resource_id: ResourceId
    asset_id: str
    duplicate_reused: bool
    link_created: bool


class ProjectStorageLocation(TypedDict):
    """A portable declaration with this device's binding status."""

    location_id: LocationId
    project_id: ProjectId
    name: str
    provider: LocationProvider
    configuration: LocationConfiguration
    bound: bool
    binding_preview: str | None
    created_at: int
    updated_at: int


class HistoryAttribution(TypedDict):
    """
    The project's current interpretation of a Git author. It confers no access or proof
    of authorship.
    """

    state: Literal["resolved", "ambiguous", "unknown", "mixed"]
    identity_id: IdentityId | None
    display_name: str | None


class HistoryAuthor(TypedDict):
    """The author recorded on a Git commit."""

    name: str
    email: str
    username: str | None
    attribution: NotRequired[HistoryAttribution]


class CardHistorySave(TypedDict):
    """One exact commit saved for a card."""

    oid: str
    parent_oids: list[str]
    authored_at: int
    committed_at: int
    message: str
    attribution: NotRequired[HistoryAttribution]


class CardHistoryEntry(TypedDict):
    """One displayed card change, possibly grouping adjacent autosaves."""

    first_oid: str
    last_oid: str
    parent_oids: list[str]
    visible_parent_oids: list[str]
    author: HistoryAuthor
    started_at: int
    ended_at: int
    kind: str
    summary: str
    commit_count: int
    is_merge: bool
    saves: list[CardHistorySave]
    resource_id: NotRequired[ResourceId]
    linked_resource_id: NotRequired[ResourceId]
    resource_title: NotRequired[str]
    language: NotRequired[str]


class CardHistoryPage(TypedDict):
    """One bounded page of saved card changes, newest first."""

    head_oid: str | None
    entries: list[CardHistoryEntry]
    next_cursor: str | None
    scan_limited: bool


class CardHistoryVersion(TypedDict):
    """A card's saved state at one commit, including an explicit absent state."""

    exists: bool
    oid: str
    title: str
    body: str


class CardHistorySnapshot(TypedDict):
    """A card's state at a selected revision."""

    card_id: CardId
    snapshot: CardHistoryVersion


class CardHistoryDiffLine(TypedDict):
    """One line in a card comparison."""

    origin: str
    text: str
    old_line: int | None
    new_line: int | None


class CardHistoryComparison(TypedDict):
    """A bounded line comparison of two saved card states."""

    before: CardHistoryVersion
    after: CardHistoryVersion
    summary: str
    added_tags: list[str]
    removed_tags: list[str]
    lines: list[CardHistoryDiffLine]
    truncated: bool


class CardHistoryRestoreResult(TypedDict):
    """A card restored from a saved state by creating a new commit."""

    card_id: CardId
    restored_from_oid: str
    result_oid: str
    title: str
    updated_at: int
    deleted_at: int | None


class HistoryAffectedPath(TypedDict):
    """A changed path with any display details found in its historical version."""

    path: str
    title: NotRequired[str]
    detail: NotRequired[str]


class HistoryAffectedObject(TypedDict):
    """Paths changed together in one commit, grouped by Holder object kind."""

    kind: HistoryObjectKind
    paths: list[str]
    items: list[HistoryAffectedPath]


class ProjectActivity(TypedDict):
    """One Git commit affecting a project."""

    oid: str
    parent_oids: list[str]
    author: HistoryAuthor
    authored_at: int
    committed_at: int
    message: str
    affected_objects: list[HistoryAffectedObject]
    is_merge: bool


class ProjectHistoryPage(TypedDict):
    """One bounded page of project activity, newest first."""

    head_oid: str | None
    activities: list[ProjectActivity]
    next_cursor: str | None
    scan_limited: bool


class ResourceHistoryRevision(TypedDict):
    """
    A commit that created, removed or changed resource metadata against its first
    parent.
    """

    oid: str
    author: HistoryAuthor
    committed_at: int
    message: str
    authored_at: NotRequired[int]


class ResourceHistoryPage(TypedDict):
    """A page of resource metadata revisions, newest first."""

    head_oid: str | None
    revisions: list[ResourceHistoryRevision]
    next_cursor: str | None
    scan_limited: bool


class ResourceHistoryMetadata(TypedDict):
    """A resource's saved descriptive metadata."""

    type: ResourceType
    label: str
    metadata: ResourceMetadata


class ResourceHistorySnapshot(TypedDict):
    """A resource's descriptive metadata at one saved revision."""

    resource_id: ResourceId
    oid: str
    snapshot: ResourceHistoryMetadata | None


class ResourceHistoryRestoreResult(TypedDict):
    """A new commit restoring an existing resource's saved descriptive metadata."""

    resource_id: ResourceId
    restored_from_oid: str
    result_oid: str


class CardOperations(Protocol):
    """The Card operations shared by daemon and embedded sessions."""

    def list_cards(
        self,
        project_id: ProjectId,
        *,
        parent: Literal["roots"] | CardId | None = None,
        tag: Tag | None = None,
        order: Literal["card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"] = "card_id_asc",
        limit: int = 200,
        cursor: str | None = None,
        include_content: bool = False,
        include_child_count: bool = False,
        card_type: Literal["any", "ai", "thread", "script"] | None = None,
    ) -> Page[CardListItem]:
        """
        Page through a project's live cards.

        By default this is what the main views show: plain cards, and with tag also the
        AI cards and threads someone gave that tag. Pass card_type for the others, such
        as a conversation's cards with its ID as parent.

        Tag result views use updated_desc, which puts the latest card update first and
        breaks ties by descending card ID. Rebuilding the projection from the same card
        files preserves this order.

        Filters combine. Each page reads current data; iterating is not a snapshot.
        """
        ...

    def search_cards(
        self,
        project_id: ProjectId,
        q: str,
        *,
        limit: int = 20,
        offset: int = 0,
    ) -> list[SearchCard]:
        """Search a project's cards, ordered by relevance, best first."""
        ...

    def get_card(
        self,
        project_id: ProjectId,
        card_id: CardId,
    ) -> Card:
        """
        Fetch a card.

        A card in the trash or in another project is not found.
        """
        ...

    def get_card_metadata(
        self,
        project_id: ProjectId,
        card_id: CardId,
    ) -> CardMetadata:
        """
        Fetch a live card's metadata without reading its content.

        A card in the trash or in another project is not found.
        """
        ...

    def get_card_breadcrumbs(
        self,
        project_id: ProjectId,
        card_id: CardId,
    ) -> list[CardBreadcrumb]:
        """
        Read a live card's path from its project root.

        The project comes first, then live ancestor cards and the requested card. A
        missing or trashed card is not found; a broken or cyclic ancestor chain is
        invalid.
        """
        ...

    def resolve_card_reference(
        self,
        request: CardReferenceResolveRequest,
    ) -> CardReferenceResolveData:
        """Resolve a card reference within a project and deletion scope."""
        ...

    def create_card(
        self,
        project_id: ProjectId,
        card: NewCard,
    ) -> Card:
        """
        Create a card.

        Fails with NotFound when the project or the parent does not exist. A parent that
        is a conversation, an AI card or a script is an InvalidArgument: the main views
        don't show those, so they wouldn't show the card either.
        """
        ...

    def update_card(
        self,
        project_id: ProjectId,
        card_id: CardId,
        update: CardUpdate,
    ) -> Card:
        """
        Change a card.

        Each field left out keeps its value, and an update that leaves every field out
        changes nothing. The title and content are written first, then the parent and
        place, each as its own change in the project's history. A card in the trash or
        in another project is not found, and neither is a new parent that does not exist
        or is in the trash; a parent under the card itself, or a conversation, AI card
        or script as the parent of a plain card, is an InvalidMove.

        A new title or content needs base_revision, the revision it was written from.
        When the card has changed since, both changes are merged as Git merges a file,
        so the card returned may hold more than was sent. Changes to the same lines or
        lines next to each other, two different new titles, and a revision Holder can't
        find are a Conflict, and nothing is saved: read the card again and redo the
        change.
        """
        ...

    def move_card(
        self,
        project_id: ProjectId,
        card_id: CardId,
        move: CardMove,
    ) -> Card:
        """
        Move a card in its project's hierarchy.

        When the card's new neighbours leave no room between their places, nearby
        siblings are re-spaced in the same change, keeping their order; other cards'
        sort_key values a caller holds may then be out of date. A card in the trash or
        in another project is not found, and neither is a target or parent that does not
        exist or is in the trash. A plain card can't go in a conversation or under an AI
        card, which the main views don't show: that is an InvalidMove. A move that
        changes nothing writes nothing.
        """
        ...

    def trash_card(
        self,
        project_id: ProjectId,
        card_id: CardId,
        *,
        children: Literal["promote", "trash_subtree"] = "promote",
    ) -> Card:
        """
        Move a card to the trash.

        The card and every card that changes with it are written as one change in the
        project's history. A card already in the trash, or in another project, is not
        found. A conversation always takes its cards with it, whatever children says.
        Returns the card as it is in the trash.
        """
        ...

    def restore_card(
        self,
        project_id: ProjectId,
        card_id: CardId,
    ) -> Card:
        """
        Restore a card from the trash.

        Restores this card only, except that a conversation brings back the cards
        trashed with it, and a reply brings back its conversation when that is in the
        trash too. It returns to its parent when that parent is live and reachable,
        otherwise to its nearest live, reachable ancestor or the top level. Children
        promoted when it was trashed stay where they are; descendants trashed with it
        stay in the trash, and come back under it when restored. A card in another
        project is not found, and one that is not in the trash is a Conflict.
        """
        ...

    def add_card_tag(
        self,
        project_id: ProjectId,
        card_id: CardId,
        tag: Tag,
    ) -> Card:
        """
        Tag a card.

        The tag is kept with the card, apart from its content, which is not changed. A
        card that already carries the tag, kept with it or written in its content, is
        left as it is. A card in the trash or in another project is not found.
        """
        ...

    def remove_card_tag(
        self,
        project_id: ProjectId,
        card_id: CardId,
        tag: Tag,
    ) -> Card:
        """
        Take a tag off a card.

        A card that does not carry the tag is left as it is. Holder does not rewrite a
        card's content, so a tag that is written there is a Conflict, and the card is
        left as it is. A card in the trash or in another project is not found.
        """
        ...

    def list_card_links(
        self,
        project_id: ProjectId,
        card_id: CardId,
        *,
        include_deleted: bool = False,
    ) -> list[Link]:
        """
        List a card's links.

        The links the card makes, newest first. A link to a missing Identity stays
        listed by ID so it can be corrected or removed. A card in the trash or in
        another project is not found.
        """
        ...

    def list_card_backlinks(
        self,
        project_id: ProjectId,
        card_id: CardId,
        *,
        scope: Literal["local", "external", "all_available"] = "local",
        include_deleted: bool = False,
    ) -> list[Link]:
        """
        List the links to a card.

        Links from cards and AI messages, newest first. External links come only from
        projects on this device, so they are never all there may be. A card in the trash
        or in another project is not found.
        """
        ...

    def add_card_link(
        self,
        project_id: ProjectId,
        card_id: CardId,
        link: NewLink,
    ) -> Link:
        """
        Link a card to something.

        Use target_type identity with a person in this project and a kind such as about,
        mentions or authored_by. A link is one target, of one type in one project, with
        one kind. Making a link that already exists sets its label and keeps when it was
        made, unless if_absent asks to leave it as it is. A target in the card's project
        must exist and not be in the trash; a card in another project may be one this
        device does not have. A card in the trash or in another project is not found,
        and neither is a target that does not exist or is in the trash.
        """
        ...

    def remove_card_link(
        self,
        project_id: ProjectId,
        card_id: CardId,
        target_type: LinkTargetType,
        target_id: LinkTargetId,
        *,
        kind: LinkKind = "ref",
        target_project_id: ProjectId | None = None,
    ) -> list[Link]:
        """
        Remove a link from a card.

        Removes the one link to that target, of that type in that project, with that
        kind, and returns the card's remaining links as list_card_links lists them by
        default. A card without that link is left as it is. A card in the trash or in
        another project is not found.
        """
        ...

    def list_card_milestones(
        self,
        project_id: ProjectId,
        card_id: CardId,
    ) -> list[Milestone]:
        """
        List a card's milestones.

        By when they were made, then by ID. A card in the trash or in another project is
        not found.
        """
        ...

    def add_card_milestone(
        self,
        project_id: ProjectId,
        card_id: CardId,
        milestone: NewMilestone,
    ) -> Milestone:
        """
        Put a milestone on a card.

        The milestone gets a new ID. Each date must be a real day or instant. Use a
        person from the card's project for each role. Repeating a person and role pair
        is invalid. A card in the trash or a card or person in another project is not
        found.
        """
        ...

    def update_card_milestone(
        self,
        project_id: ProjectId,
        card_id: CardId,
        milestone_id: MilestoneId,
        update: MilestoneUpdate,
    ) -> Milestone:
        """
        Change a milestone.

        Each field left out keeps its value, and an update that changes nothing writes
        nothing. Each date must be a real day or instant. Supplied people must exist in
        the card's project. Supply the full list of roles to correct them. A card in the
        trash or in another project is not found, and neither is a milestone that is not
        on the card.
        """
        ...

    def remove_card_milestone(
        self,
        project_id: ProjectId,
        card_id: CardId,
        milestone_id: MilestoneId,
    ) -> list[Milestone]:
        """
        Take a milestone off a card.

        Returns the card's remaining milestones, as list_card_milestones lists them. A
        card without the milestone is left as it is. A card in the trash or in another
        project is not found.
        """
        ...

    def list_card_history(
        self,
        project_id: ProjectId,
        card_id: CardId,
        *,
        limit: int = 50,
        cursor: str | None = None,
    ) -> CardHistoryPage:
        """
        List saved history for a card.

        Returns commits reachable from the captured project HEAD that changed the card.
        Adjacent autosaves may be grouped into one displayed entry.
        """
        ...

    def get_card_history_snapshot(
        self,
        project_id: ProjectId,
        card_id: CardId,
        oid: RevisionRef,
    ) -> CardHistorySnapshot:
        """
        Read a card snapshot at a selected revision, including an explicit absent state.
        """
        ...

    def compare_card_history(
        self,
        project_id: ProjectId,
        card_id: CardId,
        to_oid: RevisionRef,
        *,
        from_oid: RevisionRef | None = None,
        mode: Literal["since", "change"] = "since",
    ) -> CardHistoryComparison:
        """
        Compare saved card versions or one revision's change.

        In since mode, compares the selected before and after snapshots. In change mode,
        compares the first parent of to_oid with to_oid. A root commit has a previously
        nonexistent card as its before state; a merge uses only its first parent.
        """
        ...

    def restore_card_history_snapshot(
        self,
        project_id: ProjectId,
        card_id: CardId,
        oid: RevisionRef,
    ) -> CardHistoryRestoreResult:
        """
        Restore a card to a saved snapshot.

        Restores the complete snapshot as a new commit, preserving the old history.
        Lifecycle rules still apply: restoring a trashed snapshot promotes live
        children, and restoring a live snapshot places the card under a reachable
        parent.
        """
        ...


NATIVE_ERRORS = {
    4040: (404, "not_found"),
    4090: (409, "conflict"),
    5030: (503, "keyring_unavailable"),
    4091: (409, "key_missing"),
    5002: (500, "data_corrupted"),
    4096: (409, "repository_locked"),
    4220: (422, "invalid_move"),
    4092: (409, "hierarchy_invalid"),
    5031: (503, "history_unavailable"),
    4093: (409, "history_key_unavailable"),
    4094: (409, "revision_ambiguous"),
    4130: (413, "history_response_too_large"),
    4095: (409, "not_trashed"),
}
