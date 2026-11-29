"""Generated from the Holder contract. Run make -C contract update."""

from collections.abc import Callable
from typing import Any

from .generated.api.default import (
    get_projects_project_id_history_cards_card_id_snapshot as card_snapshot_route,
)
from .generated.models import CardHistorySnapshot, CardHistorySnapshotResponse

CARD_SNAPSHOT_OPERATION = "get_card_history_snapshot"
CARD_SNAPSHOT_NATIVE = (CARD_SNAPSHOT_OPERATION, CardHistorySnapshotResponse)


def read_card_history_snapshot(
    call: Callable[..., Any], project_id: str, card_id: str, oid: str
) -> CardHistorySnapshot:
    return call(card_snapshot_route, project_id, card_id, oid=oid)
