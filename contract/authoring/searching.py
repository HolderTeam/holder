"""Expand a Searchable resource to a project-scoped full-text search."""

from typing import Annotated

from fastapi import Query

from .resources import Parameter, Resource, register_resource_operation
from .routes import McpTool, ProjectAuthority, ResourceOperation
from .vocabulary import Int32, Record


class Searchable:
    """A resource indexed for full-text search within its project."""


def register_search(
    contract,
    resource: type[Resource],
    *,
    match: type[Record],
    query_description: str,
    doc: str,
    source_module: str,
    source_file: str,
    source_line: int,
) -> None:
    if not isinstance(resource, type) or not issubclass(resource, Resource) or not issubclass(resource, Searchable):
        raise TypeError("search requires a Searchable resource")
    collection, identity = resource._collection, resource._identity
    if not collection or "{project_id}" not in collection:
        raise ValueError(f"{resource.__name__}: search requires a project_id collection scope")
    segment = collection.rsplit("/", 1)[-1]
    project_type = resource.model_fields["project_id"].rebuild_annotation()
    register_resource_operation(
        contract,
        resource,
        "read",
        name=f"search_{segment}",
        route_path=f"/search/{segment}",
        returns=list[match],
        doc=doc,
        parameters=(
            Parameter("project_id", Annotated[project_type, Query(description="The project to search.")]),
            Parameter("q", Annotated[str, Query(min_length=1, description=query_description)]),
            Parameter("limit", Annotated[Int32, Query(ge=1)], default=20),
            Parameter("offset", Annotated[Int32, Query(ge=0)], default=0),
        ),
        authority=ProjectAuthority("read"),
        mcp=McpTool(page_limit=100),
        resource_operation=ResourceOperation(resource.__name__, identity, "searchable", "search"),
        source_module=source_module,
        source_file=source_file,
        source_line=source_line,
    )
