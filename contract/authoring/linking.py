"""Expand a Linkable resource's outgoing link and backlink reads."""

from typing import Annotated, Literal

from fastapi import Query

from .resources import Parameter, Resource, register_resource_operation
from .routes import McpTool, ProjectAuthority, ResourceOperation
from .vocabulary import HolderError, Record


class Linkable:
    """A resource that can participate in links."""


def register_link_read(
    contract,
    resource: type[Resource],
    action: Literal["links", "backlinks"],
    *,
    link: type[Record],
    not_found: type[HolderError],
    doc: str,
    cross_project: bool = False,
    deleted_description: str | None = None,
    source_module: str,
    source_file: str,
    source_line: int,
) -> None:
    """Keep MCP link reads local even when HTTP can expose external links."""
    if not isinstance(resource, type) or not issubclass(resource, Resource) or not issubclass(resource, Linkable):
        raise TypeError(f"{action} requires a Linkable resource")
    collection, identity = resource._collection, resource._identity
    if not collection or not identity or not identity.endswith("_id"):
        raise ValueError(f"{resource.__name__}: {action} requires a collection and a named identity")
    subject = identity.removesuffix("_id")
    parameters = []
    fixed: dict[str, str | bool] = {"include_deleted": False}
    if cross_project:
        if action != "backlinks":
            raise ValueError(f"{resource.__name__}: only backlinks support a scope filter")
        parameters.append(Parameter(
            "scope",
            Annotated[Literal["local", "external", "all_available"], Query(
                description=f"local lists links from the {subject}'s own project; external, links from the other "
                            "projects on this device; all_available, both.",
            )],
            default="local",
        ))
        fixed["scope"] = "local"
    if deleted_description is None:
        deleted_description = ("Include links from cards and AI messages in the trash." if action == "backlinks"
                               else "Include links to targets in the trash.")
    parameters.append(Parameter(
        "include_deleted",
        Annotated[bool, Query(description=deleted_description)],
        default=False,
    ))
    register_resource_operation(
        contract, resource, "read",
        name=f"list_{subject}_{action}",
        route_path=f"{collection}/{{{identity}}}/{action}",
        returns=list[link],
        doc=doc,
        parameters=tuple(parameters),
        errors=[not_found],
        authority=ProjectAuthority("read"),
        mcp=McpTool(fixed=fixed, local_links_only=True),
        resource_operation=ResourceOperation(resource.__name__, identity, "linkable", action),
        source_module=source_module,
        source_file=source_file,
        source_line=source_line,
    )
