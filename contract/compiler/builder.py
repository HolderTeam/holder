"""Build typed IR from checked Pydantic declarations and FastAPI operations."""

from __future__ import annotations

import copy
import enum
import inspect
import re
import types
import typing
from dataclasses import asdict, dataclass, field
from typing import Any

from fastapi import params
from fastapi.datastructures import DefaultPlaceholder
from fastapi.routing import APIRoute

try:
    from pydantic import MISSING, JsonValue, SecretStr
except ImportError:
    from pydantic import JsonValue, SecretStr
    from pydantic_core import MISSING
from pydantic import TypeAdapter, ValidationError
from pydantic.fields import FieldInfo
from pydantic_core import PydanticUndefined

from authoring import PlanningFact, PlanningFacts
from authoring.resources import Resource
from authoring.routes import Contract, Operation
from authoring.vocabulary import Bytes, HolderError, Native, OpenRecord, Record, Stream

from .errors import ContractError
from .ir import (
    AliasView,
    ConstantView,
    ContractView,
    EnumMemberView,
    EnumView,
    ErrorFieldView,
    ErrorView,
    FieldView,
    HttpBindingView,
    HttpErrorView,
    InterfaceMethodView,
    InterfaceView,
    McpToolView,
    NamedType,
    OperationView,
    ParameterView,
    ProjectAuthorityView,
    RecordView,
    ResourceOperationView,
    ResourceTypeView,
    ScalarType,
    StreamType,
    TypeRef,
)
from .rules import Declarations, Problem
from .source import APP_FILE, LoadedSource
from .status import BASE_ERROR_CODES

IR_VERSION = 1

CONSTRAINTS = ("min_length", "max_length", "pattern", "ge", "le", "gt", "lt")
METHODS = ("GET", "POST", "PUT", "PATCH", "DELETE")
PLACEHOLDER = re.compile(r"\{([A-Za-z_][A-Za-z0-9_]*)\}")
TYPE_ADAPTER = TypeAdapter(TypeRef)


def build_ir(source: LoadedSource) -> ContractView:
    """Convert checked declaration objects into the canonical typed IR."""
    return _Builder(source.modules, source.declared, source.app, source.app_source).build()


def _doc(obj: Any) -> str | None:
    text = obj.__dict__.get("__doc__") if isinstance(obj, type) else getattr(obj, "__doc__", None)
    return inspect.cleandoc(text) if text else None


@dataclass
class _Draft:
    aliases: list[AliasView] = field(default_factory=list)
    enums: list[EnumView] = field(default_factory=list)
    records: list[RecordView] = field(default_factory=list)
    errors: list[ErrorView] = field(default_factory=list)
    interfaces: list[InterfaceView] = field(default_factory=list)
    operations: list[OperationView] = field(default_factory=list)
    http: list[HttpBindingView] = field(default_factory=list)
    http_errors: list[HttpErrorView] = field(default_factory=list)
    constants: list[ConstantView] = field(default_factory=list)
    resource_types: list[ResourceTypeView] = field(default_factory=list)

    def finish(self) -> ContractView:
        return ContractView(ir_version=IR_VERSION, aliases=self.aliases, enums=self.enums,
                            records=self.records, errors=self.errors, interfaces=self.interfaces,
                            operations=self.operations, http=self.http, http_errors=self.http_errors,
                            **({"constants": self.constants} if self.constants else {}),
                            **({"resource_types": self.resource_types} if self.resource_types else {}))


@dataclass(frozen=True)
class _Signature:
    name: str
    summary: str | None
    description: str | None
    parameters: list[ParameterView]
    returns: TypeRef


class _Builder:
    def __init__(self, modules: dict[str, types.ModuleType], declared: dict[str, tuple[str, Declarations]],
                 app: types.ModuleType | None = None, app_source: str = APP_FILE):
        self.modules = modules
        self.declared = declared
        self.app = app
        self.app_source = app_source
        self.problems: list[Problem] = []
        self.draft = _Draft()
        self.where = ("", 0)
        self.names: dict[str, tuple[str, int]] = {}
        self.error_codes: dict[int, str] = {}
        self.planning_facts: list[RecordView] = []
        self.contract: Contract | None = None

    # ---- top level -------------------------------------------------------------------------

    def build(self) -> ContractView:
        for module_name, module in self.modules.items():
            display, declarations = self.declared[module_name]
            for name, line in declarations.names:
                self.where = (display, line)
                self.declare(module, name, declarations)
        self.check_planning_facts()
        if self.app is not None:
            self.operations()
        self.check_error_statuses()
        self.assign_error_codes()
        if self.problems:
            raise ContractError(self.problems)
        result = self.draft.finish()
        if self.contract is not None:
            # FastAPI owns schema production. Capture a detached JSON artifact once,
            # after declaration validation, for backends to adapt to their conventions.
            try:
                document = copy.deepcopy(self.contract.app.openapi())
                result = ContractView(**result.model_dump(exclude_unset=True), openapi=document)
            except (ValueError, TypeError) as error:
                raise ContractError([Problem(self.app_source, 1, f"cannot produce OpenAPI: {error}")]) from error
        return result

    def check_planning_facts(self) -> None:
        """Planning compares scalar values in every generated target."""
        aliases = {alias.name: alias.type for alias in self.draft.aliases}
        for record in self.planning_facts:
            source, line = self.names[record.name]
            ref = record.field("value").type
            seen = set()
            while isinstance(ref, NamedType) and ref.name in aliases and ref.name not in seen:
                seen.add(ref.name)
                ref = aliases[ref.name]
            if ref.kind not in {"string", "bool", "int32", "int64", "float64", "literal"}:
                self.problems.append(Problem(source, line, f"{record.name}.value must be a scalar planning value"))

    def problem(self, message: str) -> None:
        self.problems.append(Problem(self.where[0], self.where[1], message))

    def unique(self, name: str) -> None:
        if name in self.names:
            first = self.names[name]
            self.problem(f"{name} is already declared at {first[0]}:{first[1]}")
        self.names[name] = self.where

    def in_contract(self, obj: Any) -> bool:
        return getattr(obj, "__module__", None) in self.modules

    def declare(self, module: types.ModuleType, name: str, declarations: Declarations) -> None:
        obj = module.__dict__[name]
        source = self.where[0]
        if name in declarations.constants:
            self.unique(name)
            doc = declarations.alias_docs.get(name)
            if not doc:
                self.problem(f"{name} has no docstring")
            self.draft.constants.append(ConstantView(name=name, source=source, doc=doc, value=obj))
        elif isinstance(obj, typing.TypeAliasType):
            self.unique(name)
            self.draft.aliases.append(AliasView(name=name, source=source, doc=declarations.alias_docs.get(name),
                                                type=self.ref(obj.__value__, name)))
        elif inspect.isclass(obj) and issubclass(obj, Record):
            self.unique(name)
            self.record(obj, source)
        elif inspect.isclass(obj) and issubclass(obj, enum.StrEnum):
            self.unique(name)
            self.enum(obj, source)
        elif inspect.isclass(obj) and issubclass(obj, HolderError):
            self.unique(name)
            self.error_kind(obj, source, declarations.attribute_docs.get(name, {}))
        elif inspect.isclass(obj) and getattr(obj, "__holder_interface__", False):
            self.unique(name)
            self.interface(obj, source, declarations.class_members.get(name, []))
        else:
            self.problem(f"{name} is not a Record, StrEnum, HolderError or @host_interface")

    # ---- declarations ------------------------------------------------------------------------

    def record(self, cls: type[Record], source: str) -> None:
        if not _doc(cls):
            self.problem(f"{cls.__name__} has no docstring")
        bases = [b for b in cls.__bases__ if issubclass(b, Record) and b not in (Record, OpenRecord, Resource, PlanningFact)
                 and not _is_generic_base(b)]
        if len(bases) > 1:
            self.problem(f"{cls.__name__} extends more than one record")
        entry: dict[str, Any] = {"name": cls.__name__, "source": source, "doc": _doc(cls)}
        if issubclass(cls, OpenRecord):
            entry["open"] = True
        if bases:
            if not self.in_contract(bases[0]):
                self.problem(f"{cls.__name__} extends {bases[0].__name__}, which is not declared in the contract")
            entry["base"] = bases[0].__name__
        parameters = cls.__pydantic_generic_metadata__.get("parameters", ())
        if parameters:
            entry["type_parameters"] = [p.__name__ for p in parameters]
        own = inspect.get_annotations(cls)
        entry["fields"] = [self.record_field(cls, name) for name in cls.model_fields if name in own]
        record = RecordView(**entry)
        self.draft.records.append(record)
        if issubclass(cls, PlanningFact):
            self.planning_facts.append(record)

    def record_field(self, cls: type[Record], name: str) -> FieldView:
        info = cls.model_fields[name]
        where = f"{cls.__name__}.{name}"
        if not info.description:
            self.problem(f"{where} has no documentation; write a string under it")
        out: dict[str, Any] = {"name": name, "doc": info.description,
                               "type": self.ref(info.rebuild_annotation(), where, allow_missing=True)}
        if info.default is MISSING:
            out["omittable"] = True
        elif info.default_factory is not None:
            self.problem(f"{where}: use a plain default, not a default factory")
        elif info.default is not PydanticUndefined:
            out["default"] = self.constant(info.default, where)
        return FieldView(**out)

    def enum(self, cls: type[enum.StrEnum], source: str) -> None:
        if not _doc(cls):
            self.problem(f"{cls.__name__} has no docstring")
        self.draft.enums.append(EnumView(name=cls.__name__, source=source, doc=_doc(cls),
                                         values=[EnumMemberView(name=m.name, value=m.value) for m in cls]))

    def error_kind(self, cls: type[HolderError], source: str, docs: dict[str, str]) -> None:
        if not _doc(cls):
            self.problem(f"{cls.__name__} has no docstring")
        if cls.__bases__ != (HolderError,):
            self.problem(f"{cls.__name__}: an error kind extends HolderError directly")
        hints = typing.get_type_hints(cls, include_extras=True)
        fields = []
        for name in inspect.get_annotations(cls):
            where = f"{cls.__name__}.{name}"
            if name not in docs:
                self.problem(f"{where} has no documentation; write a string under it")
            if name in cls.__dict__:
                self.problem(f"{where}: an error kind's fields have no defaults")
            fields.append(ErrorFieldView(name=name, doc=docs.get(name), type=self.ref(hints[name], where)))
        self.draft.errors.append(ErrorView(name=cls.__name__, source=source, doc=_doc(cls), fields=fields))

    def interface(self, cls: type, source: str, members: list[str]) -> None:
        if not _doc(cls):
            self.problem(f"{cls.__name__} has no docstring")
        if typing.Protocol not in cls.__bases__:
            self.problem(f"{cls.__name__}: a host interface is a typing.Protocol")
        signatures = [self.callable(cls.__dict__[name], f"{cls.__name__}.{name}", skip_self=True,
                                    allow_bytes=True) for name in members]
        methods = [InterfaceMethodView(name=s.name, summary=s.summary, description=s.description,
                                       parameters=s.parameters, returns=s.returns) for s in signatures]
        codes = list(getattr(cls, "__holder_error_codes__", ()))
        if len(codes) != len(set(codes)) or any(not isinstance(code, str) or not code.isidentifier()
                                                 for code in codes):
            self.problem(f"{cls.__name__}: host error codes must be distinct identifiers")
        self.draft.interfaces.append(InterfaceView(name=cls.__name__, source=source, doc=_doc(cls),
                                                   methods=methods, error_codes=codes))

    def operations(self) -> None:
        """The operations registered through app.py's Contract, in registration order."""
        contracts = [v for v in vars(self.app).values() if isinstance(v, Contract)]
        if len(contracts) != 1:
            self.where = (self.app_source, 1)
            self.problem(f"{APP_FILE} must make exactly one Contract, not {len(contracts)}")
            return
        contract = contracts[0]
        self.contract = contract
        declarations = self.draft.finish()
        routes = {r.endpoint: r for r in contract.router.routes if isinstance(r, APIRoute)}
        for operation in contract.operations:
            function = operation.function
            operation_source = self.declared.get(function.__module__, (self.app_source, None))[0]
            self.where = (operation_source, function.__code__.co_firstlineno)
            self.unique(function.__name__)
            signature = self.callable(function, function.__name__, allow_stream=True,
                                      allow_bytes=operation.host is not None)
            errors = []
            for error in operation.errors:
                if not (inspect.isclass(error) and issubclass(error, HolderError) and self.in_contract(error)):
                    self.problem(f"{function.__name__}: {error!r} is not an error kind declared in the contract")
                else:
                    errors.append(error.__name__)
            host = operation.host
            valid_host = host is not None and inspect.isclass(host) and getattr(host, "__holder_interface__", False) \
                and self.in_contract(host)
            if host is not None and not valid_host:
                self.problem(f"{function.__name__}: host is not a declared @host_interface")
            if operation.authority is not None:
                self.check_project_authority(signature, operation.authority.project_argument, declarations)
            resource_view = None
            if operation.resource_operation is not None:
                resource_view = ResourceOperationView(**{
                    name: value for name, value in asdict(operation.resource_operation).items()
                    if value is not None
                })
            self.draft.operations.append(OperationView(name=signature.name, source=operation_source,
                                                       summary=signature.summary, description=signature.description,
                                                       parameters=signature.parameters, returns=signature.returns,
                                                       errors=errors, daemon_only=not operation.core,
                                                       **({"context": operation.context}
                                                          if operation.context != "required" else {}),
                                                       **({"error": operation.error} if operation.error else {}),
                                                       **({"host": host.__name__} if valid_host else {}),
                                                       **({"mcp": McpToolView(**asdict(operation.mcp))}
                                                          if operation.mcp is not None else {}),
                                                       **({"authority": ProjectAuthorityView(**asdict(operation.authority))}
                                                          if operation.authority is not None else {}),
                                                       **({"resource_operation": resource_view}
                                                          if resource_view is not None else {})))
            if host is not None and signature.returns.kind != "none":
                self.problem(f"{function.__name__}: a host registration returns None")
            self.check_context(function.__name__, operation.context, signature)
            self.check_error(function.__name__, operation.error, signature)
            if operation.route:
                self.bind(function, routes[function], operation.created_when, operation.public,
                          operation.core, operation)
        for declared in contract.resource_types:
            self.draft.resource_types.append(ResourceTypeView(
                resource=declared.resource, name=declared.name, doc=declared.doc, traits=declared.traits,
                without=dict(declared.without)))
        self.where = (self.app_source, 1)
        for error, entry in contract.errors.items():
            self.bind_error(error, entry)

    def check_project_authority(self, signature: _Signature, path: str, declarations: ContractView) -> None:
        root, *fields = path.split(".")
        project = next((parameter for parameter in signature.parameters if parameter.name == root), None)
        if project is None:
            self.problem(f"{signature.name}: project authority requires a parameter named {root}")
            return
        if "default" not in project.model_fields_set:
            ref, nullable = declarations.resolve_type(project.type)
            for name in fields:
                if nullable or not isinstance(ref, NamedType) or ref.arguments:
                    break
                try:
                    record = declarations.record(ref.name)
                    while record.base and not any(field.name == name for field in record.fields):
                        record = declarations.record(record.base)
                    field = record.field(name)
                except ValueError:
                    break
                if field.omittable or "default" in field.model_fields_set:
                    break
                ref, nullable = declarations.resolve_type(field.type)
            else:
                if ref.kind == "string" and not nullable:
                    return
        self.problem(f"{signature.name}: project authority path {path!r} must identify a required string")

    def check_context(self, name: str, context: str, signature: _Signature) -> None:
        """An operation that opens a context returns nothing else; one that closes takes and returns nothing."""
        if context in ("opens", "closes") and signature.returns.kind != "none":
            self.problem(f"{name}: an operation that {context} a context returns None")
        if context == "closes" and signature.parameters:
            self.problem(f"{name}: an operation that closes a context takes only that context")

    def check_error(self, name: str, error: str | None, signature: _Signature) -> None:
        """An operation on an error takes only that error; one that reads it returns text, one that closes it None."""
        if error is None:
            return
        if signature.parameters:
            self.problem(f"{name}: an operation on an error takes only that error")
        if error == "reads" and signature.returns.kind != "string":
            self.problem(f"{name}: an operation that reads an error returns str")
        if error == "closes" and signature.returns.kind != "none":
            self.problem(f"{name}: an operation that closes an error returns None")

    def callable(self, function: Any, where: str, skip_self: bool = False, allow_stream: bool = False,
                 allow_bytes: bool = False) -> _Signature:
        doc = _doc(function)
        if not doc:
            self.problem(f"{where} has no docstring")
        summary, _, description = (doc or "").partition("\n\n")
        hints = typing.get_type_hints(function, include_extras=True)
        parameters = []
        for parameter in inspect.signature(function).parameters.values():
            if skip_self and parameter.name == "self":
                continue
            name = f"{where}({parameter.name})"
            if parameter.kind not in (parameter.POSITIONAL_OR_KEYWORD, parameter.KEYWORD_ONLY):
                self.problem(f"{name}: parameters are plain named parameters")
                continue
            if parameter.name not in hints:
                self.problem(f"{name} has no type")
                continue
            out: dict[str, Any] = {"name": parameter.name,
                                   "type": self.ref(hints[parameter.name], name, allow_bytes=allow_bytes)}
            doc_text = _annotated_description(hints[parameter.name])
            if doc_text:
                out["doc"] = doc_text
            if parameter.default is not parameter.empty:
                out["default"] = self.constant(parameter.default, name)
            parameters.append(ParameterView(**out))
        if "return" not in hints:
            self.problem(f"{where} has no return type; write -> None for none")
        returns = self.ref(hints.get("return", type(None)), f"{where} result",
                           allow_stream=allow_stream, allow_bytes=allow_bytes)
        return _Signature(where.rpartition(".")[2], summary.strip() or None,
                          description.strip() or None, parameters, returns)

    def bind(self, function: Any, route: APIRoute, created_when: str | None = None,
             public: bool = False, core: bool = True, declaration: Operation | None = None) -> None:
        name = function.__name__
        method = next(iter(route.methods))
        if method not in METHODS:
            self.problem(f"{name}: the method must be one of {', '.join(METHODS)}, not {method}")
        hints = typing.get_type_hints(function, include_extras=True)
        markers = {}
        for parameter in inspect.signature(function).parameters:
            marker = next((m for m in typing.get_args(hints.get(parameter))[1:]
                           if isinstance(m, params.Param | params.Body)), None)
            if marker is None:
                self.problem(f"{name}({parameter}): say where it comes from, with Path(), Query() or Body()")
            elif isinstance(marker, params.Cookie):
                self.problem(f"{name}({parameter}): {type(marker).__name__.lower()} parameters are not supported yet")
            markers[parameter] = marker
        in_path = PLACEHOLDER.findall(route.path)
        for placeholder in in_path:
            if not isinstance(markers.get(placeholder), params.Path):
                self.problem(f"{name}: {{{placeholder}}} in the path is not a Path() parameter")
        for parameter, marker in markers.items():
            if isinstance(marker, params.Path) and parameter not in in_path:
                self.problem(f"{name}({parameter}): a Path() parameter must be in the path")
        body = [p for p, m in markers.items() if isinstance(m, params.Body)]
        if len(body) > 1:
            self.problem(f"{name}: {', '.join(body)} are all Body(); a route has at most one body")
        if body and (method == "GET" or (method == "DELETE" and core)):
            self.problem(f"{name}: a {method} has no body, but {body[0]} is Body()")
        for existing in self.draft.http:
            if (existing.method, existing.path) == (method, route.path):
                self.problem(f"{name}: {method} {route.path} is already the route of {existing.operation}")
        if not 200 <= route.status_code <= 299 or route.status_code == 204:
            self.problem(f"{name}: the status must be a 2xx with a body, not {route.status_code}")
        entry = {"operation": name, "method": method, "path": route.path, "path_parameters": in_path,
                 "query": [p for p, m in markers.items() if isinstance(m, params.Query)],
                 "status": route.status_code}
        headers = [p for p, m in markers.items() if isinstance(m, params.Header)]
        if headers:
            entry["headers"] = headers
        if public:
            entry["public"] = True
        if created_when is not None:
            result = next((op.returns for op in self.draft.operations if op.name == name), None)
            record = next((item for item in self.draft.records if result == NamedType(name=item.name)), None)
            if record is None or not any(slot.name == created_when and slot.type == ScalarType(kind="bool")
                                         for slot in record.fields):
                self.problem(f"{name}: created_when must name a boolean field in the result record")
            entry["created_when"] = created_when
        if body:
            entry["body"] = body[0]
        if declaration is not None:
            if declaration.operation_id is not None:
                entry["operation_id"] = declaration.operation_id
            response_class = route.response_class
            if isinstance(response_class, DefaultPlaceholder):
                response_class = response_class.value
            media_type = response_class.media_type
            if media_type is not None:
                entry["response_media_type"] = media_type
            result = self.draft.operations[-1].returns
            if declaration.raw_media_type is not None or result.kind == "bytes":
                entry["response_mode"] = "raw"
            elif isinstance(result, StreamType):
                entry["response_mode"] = "stream"
            if declaration.raw_schema is not None:
                if entry.get("response_mode") != "raw":
                    self.problem(f"{name}: raw_schema requires a raw response")
                # Validation below rejects non-JSON schema values at the compiler boundary.
                entry["raw_schema"] = copy.deepcopy(declaration.raw_schema)
            if declaration.sse_events is not None:
                if not isinstance(result, StreamType):
                    self.problem(f"{name}: named SSE events require a Stream result")
                if declaration.raw_media_type is not None:
                    self.problem(f"{name}: named SSE events cannot use raw_media_type")
                events = {}
                for event, model in declaration.sse_events.items():
                    if not isinstance(event, str) or not event or any(char in event for char in "\r\n\0"):
                        self.problem(f"{name}: SSE event names must be nonempty single-line strings, not {event!r}")
                        continue
                    if not (inspect.isclass(model) and issubclass(model, Record) and self.in_contract(model)
                            and not model.__pydantic_generic_metadata__.get("parameters")
                            and not model.__pydantic_generic_metadata__.get("origin")):
                        self.problem(f"{name}: SSE event {event} must name a declared, non-generic Record")
                        continue
                    events[event] = NamedType(name=model.__name__)
                entry["sse_events"] = events
        try:
            self.draft.http.append(HttpBindingView(**entry))
        except ValidationError as error:
            self.problem(f"{name}: invalid HTTP response metadata: {error}")

    def bind_error(self, error: Any, entry: Any) -> None:
        """An error kind's (status, code): its HTTP status, and its C error code, which is the status
        and one more digit, so that a code says what kind of failure it is to anyone who knows HTTP."""
        name = getattr(error, "__name__", repr(error))
        declared = {e.name for e in self.draft.errors}
        if not (isinstance(error, type) and name in declared and self.in_contract(error)):
            self.problem(f"Contract errors: {name} is not an error kind declared in the contract")
            return
        if not (isinstance(entry, tuple) and len(entry) == 2 and all(type(v) is int for v in entry)):
            self.problem(f"Contract errors: {name} needs (status, code), such as (404, 4040), not {entry!r}")
            return
        status, code = entry
        if not 400 <= status <= 599:
            self.problem(f"Contract errors: {name}'s status must be a 4xx or 5xx, not {status!r}")
        if not 1000 <= code <= 9999:
            self.problem(f"Contract errors: {name}'s code must have four digits, not {code!r}")
        elif code // 10 != status:
            self.problem(f"Contract errors: {name}'s code {code} must begin with its status {status}")
        owner = self.error_codes.get(code)
        if code in BASE_ERROR_CODES:
            self.problem(f"Contract errors: {name}'s code {code} is the C API's code for {BASE_ERROR_CODES[code].description}")
        elif owner is not None:
            self.problem(f"Contract errors: {name} and {owner} both have code {code}")
        else:
            self.error_codes[code] = name
        self.draft.http_errors.append(HttpErrorView(error=name, status=status))

    def assign_error_codes(self) -> None:
        """Every error kind needs a code, since the C API reports each by its code."""
        if self.app is None:
            return
        codes = {name: code for code, name in self.error_codes.items()}
        self.where = (self.app_source, 1)
        errors = []
        for error in self.draft.errors:
            if error.name not in codes:
                self.problem(f"Contract errors: {error.name} needs a status and a code, such as (404, 4040)")
                errors.append(error)
            else:
                errors.append(ErrorView(**error.model_dump(exclude_unset=True), code=codes[error.name]))
        self.draft.errors = errors

    def check_error_statuses(self) -> None:
        """Every error kind an HTTP-bound operation may fail with needs a status."""
        statuses = {e.error for e in self.draft.http_errors}
        operations = {op.name: op for op in self.draft.operations}
        for binding in self.draft.http:
            for error in operations[binding.operation].errors:
                if error not in statuses:
                    self.problem(f"{binding.operation} is a route, so its error kind {error} "
                                 "needs a status in the Contract's errors")
                    statuses.add(error)

    # ---- types -------------------------------------------------------------------------------

    def ref(self, tp: Any, where: str, allow_missing: bool = False, allow_stream: bool = False,
            allow_bytes: bool = False) -> TypeRef:
        return TYPE_ADAPTER.validate_python(self._ref(tp, where, allow_missing, allow_stream, allow_bytes))

    def _ref(self, tp: Any, where: str, allow_missing: bool = False, allow_stream: bool = False,
             allow_bytes: bool = False) -> dict[str, Any]:
        origin, args = typing.get_origin(tp), typing.get_args(tp)
        if tp is JsonValue:
            return {"kind": "json"}
        if origin is typing.Annotated:
            for item in args[1:]:
                if isinstance(item, PlanningFacts):
                    return self._ref(item.expand(args[0]), where, allow_missing, allow_stream, allow_bytes)
            native = next((item for item in args[1:] if isinstance(item, Native)), None)
            if native:
                out = {"kind": native.kind, **({"format": native.format} if native.format else {})}
            else:
                out = self._ref(args[0], where, allow_missing, allow_stream, allow_bytes)
            for item in args[1:]:
                out.update(_constraints(item))
                if isinstance(item, FieldInfo) and item.discriminator:
                    out["discriminator"] = item.discriminator if isinstance(item.discriminator, str) else None
            if native:
                # The type's own bounds are what its kind says already.
                for key in ("ge", "le"):
                    if key in out and out[key] == getattr(native, key):
                        del out[key]
            return out
        if isinstance(tp, typing.TypeAliasType):
            if not self.in_contract(tp):
                self.problem(f"{where}: {tp.__name__} is not declared in the contract")
            return {"kind": "named", "name": tp.__name__}
        if origin in (typing.Union, types.UnionType):
            if MISSING in args and not allow_missing:
                self.problem(f"{where}: only a record's fields may be omittable (MISSING)")
            present = [a for a in args if a is not MISSING]
            nullable = type(None) in present
            alternatives = [self._ref(a, where, allow_bytes=allow_bytes) for a in present if a is not type(None)]
            if not alternatives:
                self.problem(f"{where}: a union needs a type besides None")
                return {"kind": "none"}
            out = alternatives[0] if len(alternatives) == 1 else {"kind": "union", "alternatives": alternatives}
            return {"kind": "nullable", "value": out} if nullable else out
        if origin is typing.Literal:
            if not (all(isinstance(a, str) for a in args) or all(type(a) is int for a in args)):
                self.problem(f"{where}: a Literal's values are all strings or all integers")
            return {"kind": "literal", "values": list(args)}
        if origin is list:
            return {"kind": "list", "items": self._ref(args[0], where)}
        if origin is dict:
            if args[0] is not str:
                self.problem(f"{where}: a map's keys are strings")
            return {"kind": "map", "values": self._ref(args[1], where)}
        if origin is Stream:
            if not allow_stream:
                self.problem(f"{where}: only an operation's result can be a Stream")
            return {"kind": "stream", "items": self._ref(args[0], where)}
        if tp is Bytes:
            if not (allow_stream or allow_bytes):
                self.problem(f"{where}: only an operation's result can be Bytes")
            return {"kind": "bytes"}
        if tp is str:
            return {"kind": "string"}
        if tp is bool:
            return {"kind": "bool"}
        if tp is SecretStr:
            return {"kind": "secret"}
        if tp is type(None):
            return {"kind": "none"}
        if tp is int:
            self.problem(f"{where}: a bare int has no size in C; use Int32, Int64 or Timestamp")
            return {"kind": "int64"}
        if tp is float:
            self.problem(f"{where}: a bare float; use Float64")
            return {"kind": "float64"}
        if isinstance(tp, typing.TypeVar):
            return {"kind": "parameter", "name": tp.__name__}
        if inspect.isclass(tp) and issubclass(tp, Record):
            generic = tp.__pydantic_generic_metadata__
            target = generic["origin"] or tp
            if not self.in_contract(target):
                self.problem(f"{where}: {target.__name__} is not declared in the contract")
            out = {"kind": "named", "name": target.__name__}
            if generic["origin"]:
                out["arguments"] = [self._ref(a, where) for a in generic["args"]]
            return out
        if inspect.isclass(tp) and issubclass(tp, enum.StrEnum):
            if not self.in_contract(tp):
                self.problem(f"{where}: {tp.__name__} is not declared in the contract")
            return {"kind": "named", "name": tp.__name__}
        self.problem(f"{where}: {tp!r} is not a type the contract supports")
        return {"kind": "none"}

    def constant(self, value: Any, where: str) -> Any:
        if value is None or isinstance(value, (str, bool, int, float)):
            return value.value if isinstance(value, enum.Enum) else value
        self.problem(f"{where}: a default is None, a string, a number or a boolean")
        return None


def _is_generic_base(cls: type) -> bool:
    return cls.__pydantic_generic_metadata__.get("origin") is not None


def _constraints(item: Any) -> dict[str, Any]:
    if isinstance(item, FieldInfo):
        out: dict[str, Any] = {}
        for meta in item.metadata:
            out.update(_constraints(meta))
        return out
    return {name: getattr(item, name) for name in CONSTRAINTS if getattr(item, name, None) is not None}


def _annotated_description(tp: Any) -> str | None:
    if typing.get_origin(tp) is typing.Annotated:
        for item in typing.get_args(tp)[1:]:
            if isinstance(item, FieldInfo) and item.description:
                return item.description
    return None
