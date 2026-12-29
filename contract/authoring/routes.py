"""The contract's operations, written as FastAPI routes, and what C needs that HTTP does not say.

A contract's app.py makes one Contract and registers domain operation modules through it:

    contract = Contract(errors={NotFound: (404, 4040)})

    # operations/cards.py
    def register(contract: Contract) -> None:
        @contract.route("GET", "/projects/{project_id}/cards/{card_id}", errors=[NotFound])
        def get_card(project_id: Annotated[ProjectId, Path()], card_id: Annotated[CardId, Path()]) -> Card:
            \"\"\"Fetch a card.\"\"\"

A route is an ordinary FastAPI path operation on contract.router (contract.app is the FastAPI app
that includes it), whose body never runs: the daemon
serves the route, from code generated from the IR. Each parameter says where it comes from, with
FastAPI's Path(), Query(), Header() or Body(). On top of FastAPI, a route names the error kinds it
may fail with (two kinds can share a status, so the status alone does not say which), and whether
core has it (core=False for an operation only the daemon serves). An operation only core's C API
has is declared with @contract.core_operation, and is not a route. Each error kind's HTTP status and
C error code are given once, side by side, in errors.

The compiler reads the routes from contract.router, FastAPI's analysis of their paths, methods and
statuses, and the rest from the Contract.
"""

from __future__ import annotations

import inspect
import keyword
from collections.abc import Callable
from dataclasses import dataclass, field
from functools import cached_property, reduce
from operator import or_
from typing import Annotated, Any, Literal, get_args, get_origin, get_type_hints

from fastapi import APIRouter, Body, FastAPI
from fastapi.responses import Response, StreamingResponse
from fastapi.sse import EventSourceResponse
from pydantic import BaseModel

from .vocabulary import Bytes, HolderError, Record, Stream


class Envelope[T](BaseModel):
    """A success, as the daemon answers it."""

    ok: Literal[True]
    data: T

    @classmethod
    def model_parametrized_name(cls, params: tuple[type[Any], ...]) -> str:
        return "".join(_type_name(p) for p in params) + "Response"


def _type_name(value: Any) -> str:
    """A type's name in a schema's: a list of TagCount is TagCountList."""
    if get_origin(value) is list:
        return _type_name(get_args(value)[0]) + "List"
    return getattr(value, "__name__", str(value))


class Error(BaseModel):
    """What went wrong."""

    code: str
    message: str


class ErrorResponse(BaseModel):
    """A failure, as the daemon answers it."""

    ok: Literal[False]
    error: Error


class OctetStream(StreamingResponse):
    """A route whose result is bytes."""

    media_type = "application/octet-stream"


@dataclass(frozen=True)
class ProjectAuthority:
    """The project argument and access an operation requires across interfaces.

    The argument may be a dotted path through required request record fields.
    """

    access: Literal["read", "write", "full"]
    project_argument: str = "project_id"
    full_arguments: tuple[str, ...] = ()


@dataclass(frozen=True)
class McpTool:
    """Customize how a project-authorized operation is exposed through MCP. A context-free operation, which
    reads nothing of the user's, takes only a description."""

    destructive: bool = False
    idempotent: bool = False
    receipt_fields: tuple[str, ...] = ()
    page_limit: int | None = None
    page_default: int | None = None
    fixed: dict[str, str | bool] = field(default_factory=dict)
    local_links_only: bool = False
    local_link_target: tuple[str, ...] = ()
    server_assigned_id: str | None = None
    description: str | None = None
    description_note: str | None = None


@dataclass
class Operation:
    """What the contract says about an operation beyond its signature."""

    function: Callable[..., Any]
    errors: list[type[HolderError]]
    core: bool = True  # whether core's C API has it
    route: bool = True  # whether the daemon serves it over HTTP
    created_when: str | None = None  # boolean result field selecting 201 instead of 200
    public: bool = False
    operation_id: str | None = None
    sse_events: dict[str, type] | None = None
    raw_schema: dict[str, Any] | None = None
    raw_media_type: str | None = None
    mcp: McpTool | None = None
    authority: ProjectAuthority | None = None
    resource_operation: ResourceOperation | None = None
    # How the operation uses a context: "required" for the ordinary case, "none" for one that runs
    # without one (such as an offline rebuild), "opens" for one that makes a context and "closes" for
    # the one that releases it.
    context: str = "required"
    # For an operation on an error core returned rather than on a context: "reads" its message,
    # "closes" releases it. None for every other operation.
    error: str | None = None
    # A runtime registration for a host-implemented interface. Its signature is declared by
    # the interface, while this operation defines lifetime and placement in the C ABI.
    host: type | None = None


@dataclass(frozen=True)
class ResourceParent:
    """The declared parent and the path parameters of its collection."""

    resource: str
    identity: str
    collection_parameters: tuple[str, ...]


@dataclass(frozen=True)
class ResourceOperation:
    """The resource and trait role that produced an operation."""

    resource: str
    identity: str
    trait: Literal["versioned", "linkable", "tree", "searchable", "trashable", "nested", "standard", "taggable"]
    role: Literal["list", "snapshot", "compare", "links", "backlinks", "breadcrumbs", "move", "search",
                  "trash", "restore", "create", "update", "delete", "read", "add_link", "remove_link",
                  "add_tag", "remove_tag", "tag_counts", "attachments", "attach", "detach"]
    parent: ResourceParent | None = None


def operation_declaration(
    *, name: str, doc: str, parameters: list[inspect.Parameter], returns: Any,
    source_module: str, source_file: str, source_line: int,
) -> Callable[..., Any]:
    """Make an ordinary route declaration from authoring shorthand."""
    def declaration():
        raise RuntimeError("contract declarations are never executed")

    declaration.__name__ = name
    declaration.__qualname__ = name
    declaration.__doc__ = inspect.cleandoc(doc)
    declaration.__module__ = source_module
    declaration.__code__ = declaration.__code__.replace(co_filename=source_file, co_firstlineno=source_line)
    declaration.__annotations__ = {parameter.name: parameter.annotation for parameter in parameters} | {"return": returns}
    declaration.__signature__ = inspect.Signature(parameters, return_annotation=returns)
    return declaration


@dataclass
class Contract:
    """A contract's app and its operations, in the order they are declared."""

    errors: dict[type[HolderError], tuple[int, int]] = field(default_factory=dict)
    """Each error kind's HTTP status and its C error code, a status and a digit, such as (409, 4091)."""
    title: str = "Holder API"

    def __post_init__(self) -> None:
        self.router = APIRouter()
        self.operations: list[Operation] = []
        self.resource_types: list[Any] = []  # authoring.types.ResourceType

    @property
    def statuses(self) -> dict[type[HolderError], int]:
        """Each error kind's HTTP status."""
        return {error: entry[0] for error, entry in self.errors.items()
                if isinstance(entry, tuple) and entry and isinstance(entry[0], int)}

    @cached_property
    def app(self) -> FastAPI:
        """The FastAPI app of every route, made when first asked for, after they are declared."""
        app = FastAPI(title=self.title, separate_input_output_schemas=False)
        app.include_router(self.router)
        return app

    def route(self, method: str, path: str, *, errors: list[type[HolderError]] = (), status: int = 200,
              core: bool = True, created_when: str | None = None,
              responses: dict[int, dict[str, Any]] | None = None, public: bool = False,
              raw_media_type: str | None = None,
              raw_schema: dict[str, Any] | None = None,
              operation_id: str | None = None,
              sse_events: dict[str, type] | None = None,
              mcp: McpTool | None = None,
              authority: ProjectAuthority | None = None,
              resource_operation: ResourceOperation | None = None,
              context: Literal["required", "none"] = "required") -> Callable[[Callable[..., Any]], Callable[..., Any]]:
        """Declare an operation the daemon serves at method and path, answering status on success.

        context="none" declares one of core's operations that runs without a context, such as a
        text primitive; the daemon calls it without one. It belongs to no project, so it takes
        no project authority."""
        if context not in ("required", "none"):
            raise ValueError(f"a route's context must be required or none, not {context!r}")
        if context == "none" and not core:
            raise ValueError("a route without a context is one of core's operations: leave core=True")
        if context == "none" and authority is not None:
            raise ValueError("a route without a context belongs to no project and takes no authority")

        def register(function: Callable[..., Any]) -> Callable[..., Any]:
            summary, _, description = (inspect.getdoc(function) or "").partition("\n\n")
            returns = get_type_hints(function, include_extras=True).get("return")
            options: dict[str, Any] = {}
            origin = getattr(returns, "__origin__", None)
            if raw_media_type is not None:
                base = StreamingResponse if returns is Bytes else Response
                response_class = type("RawContractResponse", (base,), {"media_type": raw_media_type})
                options = {"response_class": response_class,
                           "response_model": None if returns is Bytes else returns}
            elif origin is Stream:
                options = {"response_class": EventSourceResponse, "response_model": None}
            elif returns is Bytes:
                options = {"response_class": OctetStream, "response_model": None}
            else:
                options = {"response_model": Envelope[returns]}
            options["responses"] = self.error_responses(errors)
            if responses:
                options["responses"].update(responses)
            if sse_events:
                options["responses"][status] = {"model": reduce(or_, sse_events.values())}
            if raw_media_type == "application/json" and isinstance(returns, type) and issubclass(returns, Record):
                options["responses"][status] = {"model": returns}
            elif raw_media_type and get_origin(returns) is Literal:
                options["responses"][status] = {
                    "content": {raw_media_type: {"schema": {"type": "string", "enum": list(get_args(returns))}}}
                }
            if created_when is not None:
                if status != 200:
                    raise ValueError("created_when requires status 200")
                options["responses"][201] = {"model": Envelope[returns], "description": "Created."}
            self.router.add_api_route(path, function, methods=[method], status_code=status,
                                      summary=summary.strip() or None, description=description.strip() or None,
                                      operation_id=operation_id or function.__name__, **options)
            self.operations.append(Operation(function, list(errors), core=core, created_when=created_when,
                                             public=public, operation_id=operation_id, sse_events=sse_events,
                                             raw_schema=raw_schema, raw_media_type=raw_media_type, mcp=mcp, authority=authority,
                                             resource_operation=resource_operation, context=context))
            return function

        return register

    def runtime_operation(self, *, context: str, error: str | None = None, host: type | None = None,
                          errors: list[type[HolderError]] = ()) -> Callable[[Callable[..., Any]], Callable[..., Any]]:
        """Declare one of core's runtime operations, which the daemon does not serve: context="none" runs
        without a context, "opens" makes one (its result) and "closes" releases the one it is given. With
        context="none", error="reads" reads an error core returned (its result) and error="closes" releases it."""
        if context not in ("none", "opens", "closes") and not (context == "required" and host is not None):
            raise ValueError(f"runtime_operation context must be none, opens or closes, not {context!r}")
        if error not in (None, "reads", "closes"):
            raise ValueError(f"runtime_operation error must be reads or closes, not {error!r}")
        if error is not None and context != "none":
            raise ValueError("an operation on an error takes no context: use context=\"none\"")
        if host is not None and (context not in ("none", "required") or error is not None):
            raise ValueError("a host registration uses context=\"none\" or \"required\" and no error handle")

        def register(function: Callable[..., Any]) -> Callable[..., Any]:
            self.operations.append(Operation(function, list(errors), route=False, context=context, error=error,
                                             host=host))
            return function

        return register

    def error_responses(self, errors: list[type[HolderError]]) -> dict[int | str, dict[str, Any]]:
        """A route's failures: an invalid argument, each of its error kinds by status, and the rest."""
        descriptions: dict[int, list[str]] = {400: ["Invalid argument."]}
        for error in errors:
            if error in self.statuses:  # the extractor reports a kind without one
                descriptions.setdefault(self.statuses[error], []).append(inspect.getdoc(error) or error.__name__)
        descriptions.setdefault(500, []).append("Unexpected failure.")
        return {status: {"model": ErrorResponse, "description": " ".join(texts)}
                for status, texts in sorted(descriptions.items())}

    def core_operation(self, *, errors: list[type[HolderError]] = ()) -> Callable[[Callable[..., Any]], Callable[..., Any]]:
        """Declare an operation only core's C API has; the daemon does not serve it."""

        def register(function: Callable[..., Any]) -> Callable[..., Any]:
            self.operations.append(Operation(function, list(errors), route=False))
            return function

        return register

    def device_setting(
        self, path: str, *, read_name: str, read_response: type[Record], read_doc: str,
        write_name: str, write_request: type[Record], write_doc: str,
        write_response: type[Record] | None = None,
    ) -> None:
        """Declare authenticated daemon GET and PUT operations on the same settings path."""
        if any(not name.isidentifier() or keyword.iskeyword(name) for name in (read_name, write_name)):
            raise ValueError("device setting operation names must be Python identifiers")

        caller = inspect.currentframe().f_back
        try:
            source = {
                "source_module": caller.f_globals["__name__"],
                "source_file": caller.f_code.co_filename,
                "source_line": caller.f_lineno,
            }
        finally:
            del caller
        read = operation_declaration(name=read_name, doc=read_doc, parameters=[], returns=read_response, **source)
        request = inspect.Parameter("request", inspect.Parameter.POSITIONAL_OR_KEYWORD,
                                    annotation=Annotated[write_request, Body()])
        write = operation_declaration(name=write_name, doc=write_doc, parameters=[request],
                                      returns=write_response or read_response, **source)
        self.route("GET", path, core=False, raw_media_type="application/json")(read)
        self.route("PUT", path, core=False, raw_media_type="application/json")(write)

    def resource_type(self, resource, name: str | None, **options) -> None:
        """Declare a type of [resource]: the traits it has, and why it leaves out the others."""
        from .types import register_resource_type

        register_resource_type(self, resource, name, **options)

    def resource(self, resource, action: str, **options) -> None:
        """Expand a standard resource operation or trait before compiler extraction."""
        from .linking import register_link_read
        from .resources import register_resource_operation
        from .searching import register_search
        from .versioning import register_versioned_resource

        caller = inspect.currentframe().f_back
        try:
            source = {
                "source_module": caller.f_globals["__name__"],
                "source_file": caller.f_code.co_filename,
                "source_line": caller.f_lineno,
            }
            if action == "versioned":
                register_versioned_resource(self, resource, **source, **options)
            elif action in {"links", "backlinks"}:
                register_link_read(self, resource, action, **source, **options)
            elif action == "search":
                register_search(self, resource, **source, **options)
            else:
                register_resource_operation(self, resource, action, **source, **options)
        finally:
            del caller
