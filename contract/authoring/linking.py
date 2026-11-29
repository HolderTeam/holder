"""Expand a Linkable resource's backlink read."""

from typing import Annotated, Literal

from fastapi import Query

from .resources import Parameter, Resource, register_resource_operation
from .routes import McpTool, ProjectAuthority
from .vocabulary import HolderError, Record


class Linkable:
    """A resource that can be the target of links."""


def register_backlinks(
    contract,
    resource: type[Resource],
    *,
    link: type[Record],
    not_found: type[HolderError],
    doc: str,
    cross_project: bool = False,
    source_module: str,
    source_file: str,
    source_line: int,
) -> None:
    """Keep MCP backlinks local even when the HTTP read supports external links."""
    if not isinstance(resource, type) or not issubclass(resource, Resource) or not issubclass(resource, Linkable):
        raise TypeError("backlinks require a Linkable resource")
    collection, identity = resource._collection, resource._identity
    if not collection or not identity or not identity.endswith("_id"):
        raise ValueError(f"{resource.__name__}: backlinks require a collection and a named identity")
    subject = identity.removesuffix("_id")
    parameters = []
    fixed: dict[str, str | bool] = {"include_deleted": False}
    if cross_project:
        parameters.append(Parameter(
            "scope",
            Annotated[Literal["local", "external", "all_available"], Query(
                description=f"local lists links from the {subject}'s own project; external, links from the other "
                            "projects on this device; all_available, both.",
            )],
            default="local",
        ))
        fixed["scope"] = "local"
    parameters.append(Parameter(
        "include_deleted",
        Annotated[bool, Query(description="Include links from cards and AI messages in the trash.")],
        default=False,
    ))
    register_resource_operation(
        contract, resource, "read",
        name=f"list_{subject}_backlinks",
        route_path=f"{collection}/{{{identity}}}/backlinks",
        returns=list[link],
        doc=doc,
        parameters=tuple(parameters),
        errors=[not_found],
        authority=ProjectAuthority("read"),
        mcp=McpTool(fixed=fixed, local_links_only=True),
        source_module=source_module,
        source_file=source_file,
        source_line=source_line,
    )
