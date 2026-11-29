"""Generate shared Python workspace types from the compiler result."""

import json
import re
from textwrap import wrap

from compiler.ir import ContractView, NamedType, TypeRef
from generators.common import Unsupported
from generators.core.abi import snake

PATH = "python/src/holder/_workspace_contract.py"
ADAPTERS_PATH = "python/src/holder/_workspace_adapters.py"
OPERATIONS = ("list_cards", "search_cards", "get_card", "get_card_metadata", "get_card_breadcrumbs", "resolve_card_reference", "create_card", "update_card", "move_card", "trash_card", "restore_card", "add_card_tag", "remove_card_tag", "list_card_links", "list_card_backlinks", "add_card_link", "remove_card_link", "list_card_milestones", "add_card_milestone", "update_card_milestone", "remove_card_milestone", "list_card_history", "get_card_history_snapshot", "compare_card_history", "restore_card_history_snapshot")

SCALARS = {"string": "str", "int32": "int", "int64": "int", "float64": "float", "bool": "bool"}


def annotation(ref: TypeRef) -> str:
    match ref.kind:
        case "named":
            if ref.arguments:
                return f"{ref.name}[{', '.join(map(annotation, ref.arguments))}]"
            return ref.name
        case "parameter":
            return ref.name
        case "nullable":
            return f"{annotation(ref.value)} | None"
        case "list":
            return f"list[{annotation(ref.items)}]"
        case "map":
            return f"dict[str, {annotation(ref.values)}]"
        case "literal":
            return f"Literal[{', '.join(map(json.dumps, ref.values))}]"
        case "union":
            return " | ".join(map(annotation, ref.alternatives))
        case kind if kind in SCALARS:
            return SCALARS[kind]
        case _:
            raise Unsupported(f"Python Card type: {ref.kind}")


def docstring(text: str, indent: str) -> list[str]:
    if "\n" not in text and len(text) + len(indent) < 88:
        return [f'{indent}"""{text}"""']
    paragraphs = text.split("\n\n")
    lines = [f'{indent}"""']
    for paragraph in paragraphs:
        if len(lines) > 1:
            lines.append("")
        lines.extend(wrap(paragraph, width=88, initial_indent=indent, subsequent_indent=indent))
    return [*lines, f'{indent}"""']


def generate_python_workspace_adapters(ir: ContractView) -> str:
    snapshots = [
        (operation, resource) for operation in ir.operations
        if (resource := operation.resource_operation) is not None
        and (resource.resource, resource.trait, resource.role) == ("Card", "versioned", "snapshot")
    ]
    if len(snapshots) != 1:
        raise Unsupported("Python needs exactly one Versioned Card snapshot operation")
    [(snapshot, resource)] = snapshots
    bindings = [binding for binding in ir.http if binding.operation == snapshot.name]
    if len(bindings) != 1 or snapshot.daemon_only:
        raise Unsupported("Python Card snapshots need HTTP and native bindings")
    (binding,) = bindings
    result = snapshot.returns
    authority = snapshot.authority
    if (
        binding.method != "GET" or binding.response_mode != "envelope" or binding.body is not None
        or authority is None or authority.access != "read" or authority.project_argument != "project_id"
        or resource.identity != "card_id"
        or binding.path_parameters != [authority.project_argument, resource.identity]
        or binding.query != ["oid"] or not isinstance(result, NamedType) or result.arguments
    ):
        raise Unsupported("Python Card snapshots need a project-scoped GET with one revision and a record result")
    ir.record(result.name)
    endpoint = binding.operation_id or "get_" + re.sub(r"[^a-zA-Z0-9_]+", "_", binding.path).strip("_")
    return f'''"""Generated from the Holder contract. Run make -C contract update."""

from collections.abc import Callable
from typing import Any

from .generated.api.default import (
    {endpoint} as card_snapshot_route,
)
from .generated.models import {result.name}, {result.name}Response

CARD_SNAPSHOT_OPERATION = "{snapshot.name}"
CARD_SNAPSHOT_NATIVE = (CARD_SNAPSHOT_OPERATION, {result.name}Response)


def read_card_history_snapshot(
    call: Callable[..., Any], project_id: str, card_id: str, oid: str
) -> {result.name}:
    return call(card_snapshot_route, project_id, card_id, oid=oid)
'''


def generate_python_workspace(ir: ContractView) -> str:
    operations = [ir.operation(name) for name in OPERATIONS]
    lines = [
        '"""Generated from the Holder contract. Run make -C contract update."""',
        "",
        "from typing import Literal, NotRequired, Protocol, TypedDict",
        "",
    ]
    for name in ("ProjectId", "ProjectName", "GitRemoteUrl", "PrivacyMode", "CardId", "Tag", "TrashItemType", "LinkKind", "LinkTargetType", "LinkTargetId", "MilestoneId", "MilestoneRole", "Day", "DateTime", "MilestoneText", "ResourceId", "ResourceType", "ResourceMetadata", "LocationId", "LocationProvider", "LocationConfiguration", "RevisionRef", "HistoryObjectKind"):
        lines.append(f"{name} = {annotation(ir.alias(name))}")
    order = next(parameter.type for parameter in ir.operation("list_projects").parameters if parameter.name == "order")
    lines.append(f"ProjectListOrder = {annotation(order)}")
    for name in ("CardMetadata", "CardBreadcrumb", "TagOccurrence", "CardListItem", "Card", "NewCard", "CardUpdate", "CardMove", "Page", "Project", "ProjectUpdate", "TrashItem", "TrashDeleteResult", "TagCount", "CardReferenceResolveRequest", "CardReferenceCandidate", "CardReferenceResolveData", "SearchCard", "Link", "NewLink", "LinkKindLabels", "MilestoneDate", "Milestone", "NewMilestone", "MilestoneUpdate", "CalendarMilestone", "Calendar", "AssetPlacement", "ResourceAsset", "Resource", "NewResource", "ResourceUpdate", "AssetImport", "ProjectStorageLocation", "HistoryAuthor", "CardHistorySave", "CardHistoryEntry", "CardHistoryPage", "CardHistoryVersion", "CardHistorySnapshot", "CardHistoryDiffLine", "CardHistoryComparison", "CardHistoryRestoreResult", "HistoryAffectedPath", "HistoryAffectedObject", "ProjectActivity", "ProjectHistoryPage"):
        record = ir.record(name)
        base = record.base or "TypedDict"
        if record.type_parameters:
            name += f"[{', '.join(record.type_parameters)}]"
        lines.extend(["", "", f"class {name}({base}):", *docstring(record.doc or record.name, "    "), ""])
        for field in record.fields:
            hint = annotation(field.type)
            if field.omittable or "default" in field.model_fields_set:
                hint = f"NotRequired[{hint}]"
            lines.append(f"    {field.name}: {hint}")

    lines.extend(
        [
            "",
            "",
            "class CardOperations(Protocol):",
            '    """The Card operations shared by daemon and embedded sessions."""',
        ]
    )
    for operation in operations:
        lines.extend(["", "    def " + operation.name + "(", "        self,"])
        optional = False
        for parameter in operation.parameters:
            has_default = "default" in parameter.model_fields_set
            if has_default and not optional:
                lines.append("        *,")
                optional = True
            default = ""
            if has_default:
                value = parameter.default
                default = f" = {json.dumps(value) if isinstance(value, str) else repr(value)}"
            lines.append(f"        {parameter.name}: {annotation(parameter.type)}{default},")
        lines.extend(
            [
                f"    ) -> {annotation(operation.returns)}:",
                *docstring("\n\n".join(filter(None, (operation.summary, operation.description))), "        "),
                "        ...",
            ]
        )
    errors = {error for operation in operations for error in operation.errors}
    errors.update(ir.operation("delete_project_trash_item").errors)
    statuses = {item.error: item.status for item in ir.http_errors}
    lines.extend(["", "", "NATIVE_ERRORS = {"])
    for error in ir.errors:
        if error.name in errors:
            lines.append(f'    {error.code}: ({statuses[error.name]}, "{snake(error.name)}"),')
    lines.extend(["}", ""])
    return "\n".join(lines)
