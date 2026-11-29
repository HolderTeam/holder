"""History operations."""

from typing import Annotated

from fastapi import Path, Query

from authoring import Contract, Int32, McpTool, ProjectAuthority

from ..cards.models import Card, CardId
from ..errors import NotFound
from ..projects.ids import ProjectId
from .errors import HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable, RevisionAmbiguous
from .models import (
    CardHistoryComparison,
    CardHistoryPage,
    CardHistoryRestoreResult,
    CardHistorySnapshot,
    HistoryObjectKind,
    ProjectHistoryPage,
    RevisionRef,
)


def register(contract: Contract) -> None:
    @contract.route("GET", "/projects/{project_id}/history",
                    authority=ProjectAuthority("read"),
                    mcp=McpTool(page_limit=50, page_default=20),
                    errors=[NotFound, HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable])
    def list_project_history(
        project_id: Annotated[ProjectId, Path()],
        limit: Annotated[Int32, Query(ge=1, le=200)] = 50,
        cursor: Annotated[str | None, Query(description="A full commit OID from next_cursor.")] = None,
        kind: Annotated[HistoryObjectKind | None, Query(description="Only activities affecting this object kind.")] = None,
    ) -> ProjectHistoryPage:
        """Return bounded, cursor-paginated Git activities for a project.

        Each commit groups its changed paths by Holder object kind. Unrecognised paths remain visible as unknown.
        A missing decryption key is HistoryKeyUnavailable; other history read failures are HistoryUnavailable.
        """


    contract.resource(
        Card,
        "versioned",
        page=CardHistoryPage,
        comparison=CardHistoryComparison,
        snapshot=CardHistorySnapshot,
        revision=RevisionRef,
        not_found=NotFound,
        errors=(HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable),
        ambiguous=RevisionAmbiguous,
    )


    @contract.route("POST", "/projects/{project_id}/history/cards/{card_id}/restore",
                    authority=ProjectAuthority("full"), mcp=McpTool(destructive=True),
                    errors=[NotFound, RevisionAmbiguous, HistoryKeyUnavailable, HistoryUnavailable])
    def restore_card_history_snapshot(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        oid: Annotated[RevisionRef, Query(description="The revision containing the snapshot to restore.")],
    ) -> CardHistoryRestoreResult:
        """Restore a card to a saved snapshot.

        Restores the complete snapshot as a new commit, preserving the old history. Lifecycle rules still apply:
        restoring a trashed snapshot promotes live children, and restoring a live snapshot places the card under a
        reachable parent.
        """
