"""Project-scoped search results and lazy pagination."""

from __future__ import annotations

from dataclasses import dataclass, field
from functools import cached_property
from typing import TYPE_CHECKING, Any, Self, cast, override

from .._workspace_adapters import read_card_search, read_resource_search
from ..collections import Collection

if TYPE_CHECKING:
    from .card import Card
    from .project import Project
    from .resource import Resource


def validate_search_query(query: str) -> None:
    if not isinstance(query, str):
        raise TypeError("query must be a string")
    if not query.strip():
        raise ValueError("query must be nonempty")


class _SearchCollection[T](Collection[T]):
    _page_size = 100

    def __init__(self, project: Project, query: str) -> None:
        self._project = project
        super().__init__(project._holder, {"q": query})

    @override
    def _clone(self, query: dict[str, Any]) -> Self:
        return type(self)(self._project, query["q"])

    @override
    def _fetch_page(self) -> tuple[list[T], int | None]:
        offset = cast(int, self._next or 0)
        rows = self._read_results(self._page_size, offset)
        return rows, offset + len(rows) if len(rows) == self._page_size else None

    def _read_results(self, limit: int, offset: int) -> list[T]:
        raise NotImplementedError


class CardSearchCollection(_SearchCollection["CardSearchResult"]):
    """Lazy relevance-ordered card results."""

    @override
    def _read_results(self, limit: int, offset: int) -> list[CardSearchResult]:
        data = read_card_search(
            self._holder._call,
            self._project.id,
            self._query["q"],
            limit=limit,
            offset=offset,
        )
        return [CardSearchResult._from(self._project, item) for item in data]


class ResourceSearchCollection(_SearchCollection["ResourceSearchResult"]):
    """Lazy relevance-ordered matches from resource metadata."""

    @override
    def _read_results(self, limit: int, offset: int) -> list[ResourceSearchResult]:
        data = read_resource_search(
            self._holder._call,
            self._project.id,
            self._query["q"],
            limit=limit,
            offset=offset,
        )
        return [
            ResourceSearchResult(row.resource_id, row.label, row.snippet, row.rank, self._project)
            for row in data
        ]


@dataclass(frozen=True, eq=False)
class CardSearchResult:
    """Search metadata from one query, with lazy access to the current card."""

    card_id: str
    title: str
    created_at: int
    updated_at: int
    snippet: str
    rank: float
    _project: Project = field(repr=False, compare=False)

    @cached_property
    def card(self) -> Card:
        return self._project.cards.get(self.card_id)

    @classmethod
    def _from(cls, project: Project, data: Any) -> Self:
        return cls(
            card_id=data.card_id,
            title=data.title,
            created_at=data.created_at,
            updated_at=data.updated_at,
            snippet=data.snippet,
            rank=data.rank,
            _project=project,
        )


@dataclass(frozen=True, eq=False)
class ResourceSearchResult:
    """One metadata match, with lazy access to the current resource."""

    resource_id: str
    label: str
    snippet: str
    rank: float
    _project: Project = field(repr=False, compare=False)

    @cached_property
    def resource(self) -> Resource:
        return self._project.resources.get(self.resource_id)
