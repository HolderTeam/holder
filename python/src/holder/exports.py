"""Detached project records for analysis and export."""

from collections.abc import Iterable, Iterator
from itertools import batched
from typing import Literal, NotRequired, Protocol, TypedDict

from ._workspace_contract import CardListItem, CardOperations, Link, Milestone, TagCount
from ._workspace_contract import Project as ProjectRecord
from ._workspace_contract import Resource as ResourceRecord
from .exceptions import ProtocolError

type _CardOrder = Literal["card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"]
type _CardType = Literal["any", "ai", "thread", "script"] | None


class TagMembership(TypedDict):
    """A normalized tag carried by a live card in a project."""

    project_id: str
    card_id: str
    tag: str


class ProjectRecords(TypedDict):
    """Detached records for one project and its live cards."""

    project: ProjectRecord
    cards: list[CardListItem]
    links: list[Link]
    tag_memberships: list[TagMembership]
    milestones: list[Milestone]
    resources: NotRequired[list[ResourceRecord]]


class _ExportSession(Protocol):
    card_operations: CardOperations

    def get_project(self, project_id: str) -> ProjectRecord: ...
    def list_project_tags(self, project_id: str) -> list[TagCount]: ...
    def list_resources(self, project_id: str) -> list[ResourceRecord]: ...


class _ProjectExportSession(Protocol):
    def list_projects(self) -> list[ProjectRecord]: ...

    def export_project_records(
        self, project_id: str, *, include_content: bool = False, include_resources: bool = False
    ) -> ProjectRecords: ...


def iter_project_records(
    session: _ProjectExportSession,
    *,
    project_ids: Iterable[str] | None = None,
    include_content: bool = False,
    include_resources: bool = False,
) -> Iterator[ProjectRecords]:
    """Yield one detached export per selected project from an open session.

    Omit project_ids to export every project in the session. Explicit project
    IDs are used once, in the order supplied. Each project's records reflect current data.
    Set include_resources to include resource metadata and asset records.
    """
    if isinstance(project_ids, str):
        raise TypeError("Pass project_ids as a collection of project IDs")
    if project_ids is None:
        project_ids = (project["project_id"] for project in session.list_projects())
    seen: set[str] = set()
    for project_id in project_ids:
        if project_id in seen:
            continue
        seen.add(project_id)
        if include_resources:
            yield session.export_project_records(
                project_id, include_content=include_content, include_resources=True
            )
        else:
            yield session.export_project_records(project_id, include_content=include_content)


def iter_card_records(
    cards: CardOperations,
    project_id: str,
    *,
    include_content: bool = False,
    parent: str | None = None,
    tag: str | None = None,
    order: _CardOrder = "card_id_asc",
    card_type: _CardType = None,
) -> Iterator[CardListItem]:
    """Yield detached live card records from a project, in card ID order by default.

    Pass ``parent="roots"`` for root cards or a parent card ID for its children.
    By default these are the cards the main views show; pass ``card_type="any"`` for
    AI cards and threads as well, or ``"ai"`` or ``"thread"`` for only those.
    Parent and tag filters combine. Keep the session open while iterating.
    Each page reads current data, so edits can appear in the export.
    """
    return _iter_card_records(
        cards,
        project_id,
        include_content=include_content,
        parent=parent,
        tag=tag,
        order=order,
        card_type=card_type,
    )


def iter_card_batches(
    cards: CardOperations,
    project_id: str,
    *,
    batch_size: int = 256,
    include_content: bool = False,
    parent: str | None = None,
    tag: str | None = None,
    order: _CardOrder = "card_id_asc",
    card_type: _CardType = None,
) -> Iterator[list[CardListItem]]:
    """Yield detached batches of live cards with the same filters as iter_card_records.

    Only the last batch may contain fewer than ``batch_size`` records. The
    underlying backend may serve several pages per batch.
    """
    if isinstance(batch_size, bool) or not isinstance(batch_size, int):
        raise TypeError("batch_size must be a positive integer")
    if batch_size < 1:
        raise ValueError("batch_size must be a positive integer")

    # This is the shared card listing limit when bodies are requested.
    page_size = min(batch_size, 1000)
    records = _iter_card_records(
        cards,
        project_id,
        include_content=include_content,
        parent=parent,
        tag=tag,
        order=order,
        card_type=card_type,
        limit=page_size,
    )
    if batch_size == page_size:
        for group in batched(records, batch_size):
            yield list(group)
        return

    # On 3.12, batched() allocates room for the whole requested size up front.
    # Grow large batches as records arrive to avoid allocating for nonexistent rows.
    batch: list[CardListItem] = []
    for record in records:
        batch.append(record)
        if len(batch) == batch_size:
            yield batch
            batch = []
    if batch:
        yield batch


def _iter_card_records(
    cards: CardOperations,
    project_id: str,
    *,
    include_content: bool,
    parent: str | None,
    tag: str | None,
    order: _CardOrder,
    card_type: _CardType,
    limit: int = 200,
) -> Iterator[CardListItem]:
    cursor = None
    seen_cursors: set[str] = set()
    while True:
        page = cards.list_cards(
            project_id,
            cursor=cursor,
            include_content=include_content,
            parent=parent,
            tag=tag,
            order=order,
            card_type=card_type,
            limit=limit,
        )
        items, cursor = page["items"], page["next_cursor"]
        if cursor is not None:
            if not cursor or not items or cursor in seen_cursors:
                raise ProtocolError("Card export pagination did not advance")
            seen_cursors.add(cursor)
        yield from items
        if cursor is None:
            return


def _export_project_records(
    session: _ExportSession, project_id: str, *, include_content: bool, include_resources: bool
) -> ProjectRecords:
    project = session.get_project(project_id)
    cards = session.card_operations
    card_records = list(
        iter_card_records(
            cards, project_id, include_content=include_content, card_type="any"
        )
    )
    links: list[Link] = []
    milestones: list[Milestone] = []
    for card in card_records:
        card_id = card["card_id"]
        links.extend(cards.list_card_links(project_id, card_id))
        milestones.extend(cards.list_card_milestones(project_id, card_id))

    card_ids = {card["card_id"] for card in card_records}
    memberships: list[TagMembership] = []
    if card_ids:
        for count in session.list_project_tags(project_id):
            tag = count["tag"]
            memberships.extend(
                {"project_id": project_id, "card_id": card["card_id"], "tag": tag}
                for card in iter_card_records(cards, project_id, tag=tag)
                if card["card_id"] in card_ids
            )

    records: ProjectRecords = {
        "project": project,
        "cards": card_records,
        "links": links,
        "tag_memberships": memberships,
        "milestones": milestones,
    }
    if include_resources:
        records["resources"] = session.list_resources(project_id)
    return records
