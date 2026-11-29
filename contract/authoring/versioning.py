"""Expand a Versioned resource to the standard history reads."""

from typing import Annotated, Literal

from fastapi import Query

from .resources import Parameter, Resource, register_resource_operation
from .routes import McpTool, ProjectAuthority, ResourceOperation
from .vocabulary import Int32


class Versioned:
    """A resource with saved revisions that can be listed, read and compared."""


def register_versioned_resource(
    contract,
    resource: type[Resource],
    *,
    page,
    comparison,
    snapshot,
    revision,
    not_found: type,
    errors: tuple[type, ...],
    ambiguous: type,
    source_module: str,
    source_file: str,
    source_line: int,
) -> None:
    if not isinstance(resource, type) or not issubclass(resource, Resource) or not issubclass(resource, Versioned):
        raise TypeError("history operations require a Versioned resource")
    collection, identity = resource._collection, resource._identity
    if not collection or not identity or not identity.endswith("_id"):
        raise ValueError(f"{resource.__name__}: history requires a collection and a named identity")
    parent, _, segment = collection.rpartition("/")
    subject = identity.removesuffix("_id")
    path = f"{parent}/history/{segment}/{{{identity}}}"
    revision_errors = [not_found, ambiguous, *errors]

    def read(role, name, route_path, returns, doc, parameters, errors, **options):
        register_resource_operation(
            contract, resource, "read",
            name=name, route_path=route_path, returns=returns, doc=doc, parameters=parameters,
            errors=errors, authority=ProjectAuthority("read"), source_module=source_module,
            source_file=source_file, source_line=source_line,
            resource_operation=ResourceOperation(resource.__name__, identity, "versioned", role), **options,
        )

    read(
        "list",
        f"list_{subject}_history", path, page,
        f"""List saved history for a {subject}.

        Returns commits reachable from the captured project HEAD that changed the {subject}. Adjacent autosaves may be
        grouped into one displayed entry.
        """,
        (
            Parameter("limit", Annotated[Int32, Query(ge=1, le=200)], default=50),
            Parameter("cursor", Annotated[str | None, Query(description="A full commit ID from next_cursor.")], default=None),
        ),
        [not_found, *errors],
        mcp=McpTool(page_limit=50, page_default=20),
    )
    read(
        "compare",
        f"compare_{subject}_history", f"{path}/compare", comparison,
        f"""Compare saved {subject} versions or one revision's change.

        In since mode, compares the selected before and after snapshots. In change mode, compares the first parent
        of to_oid with to_oid. A root commit has a previously nonexistent {subject} as its before state; a merge uses only
        its first parent.
        """,
        (
            Parameter("to_oid", Annotated[revision, Query(description="The ending revision, or the change to inspect.")]),
            Parameter("from_oid", Annotated[revision | None, Query(description="Required in since mode; ignored in change mode.")],
                      default=None),
            Parameter("mode", Annotated[Literal["since", "change"], Query(
                description="Compare two snapshots or one introduced change.")], default="since"),
        ),
        revision_errors,
    )
    read(
        "snapshot",
        f"get_{subject}_history_snapshot", f"{path}/snapshot", snapshot,
        f"Read a {subject} snapshot at a selected revision, including an explicit absent state.",
        (Parameter("oid", Annotated[revision, Query(description=f"The revision containing the {subject} snapshot.")]),),
        revision_errors,
    )
