"""Search operations."""

from typing import Annotated

from fastapi import Query

from authoring import Contract, Int32, McpTool, ProjectAuthority
from authoring.routes import ResourceOperation

from ..cards.models import Card
from ..projects.ids import ProjectId
from ..resources.models import Resource
from .models import SearchCard, SearchMessage, SearchPdfMatch, SearchResource


def register(contract: Contract) -> None:
    contract.resource(
        Card,
        "search",
        match=SearchCard,
        query_description="An SQLite FTS5 query for card titles and bodies.",
        doc="Search a project's cards, ordered by relevance, best first.",
    )


    @contract.route("GET", "/search/ai",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    resource_operation=ResourceOperation("AiMessage", "message_id", "searchable", "search"))
    def search_ai_messages(
        project_id: Annotated[ProjectId, Query(description="The project to search.")],
        q: Annotated[str, Query(min_length=1, description="An SQLite FTS5 query for AI message content.")],
        limit: Annotated[Int32, Query(ge=1)] = 20,
        offset: Annotated[Int32, Query(ge=0)] = 0,
    ) -> list[SearchMessage]:
        """Search a project's AI messages, ordered by relevance, best first."""


    contract.resource(
        Resource,
        "search",
        match=SearchResource,
        query_description="An SQLite FTS5 query for resource labels, types, and metadata.",
        doc="Search a project's resources, ordered by relevance, best first.",
    )


    @contract.route("GET", "/search/pdf-pages", authority=ProjectAuthority("read"))
    def search_pdf_pages(
        project_id: Annotated[ProjectId, Query(description="The project to search.")],
        q: Annotated[str, Query(min_length=1, description="An SQLite FTS5 query applied to each PDF page.")],
        limit: Annotated[Int32, Query(ge=1)] = 20,
        offset: Annotated[Int32, Query(ge=0)] = 0,
    ) -> list[SearchPdfMatch]:
        """Search saved PDF pages in a project, ordered by relevance, best first."""
