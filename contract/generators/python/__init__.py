"""Generate shared Python workspace types from the compiler result."""

import json
from textwrap import wrap

from compiler.ir import ContractView, ListType, LiteralType, NamedType, TypeRef
from generators.common import Unsupported
from generators.core.abi import snake

PATH = "python/src/holder/_workspace_contract.py"
ADAPTER_SPEC_PATH = "python/openapi/workspace-adapters.json"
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


def project_date_query_adapters(ir: ContractView) -> dict[str, dict]:
    """Project queries span cards and use the declared operations directly."""
    adapters = {}
    # Each adapter: its bounds, one optional filter, and any optional flags with their defaults.
    for key, name, bounds, bound_type, filter_name, flags, result, returns_list in (
        ("milestones_by_day", "list_milestones_by_day", ("first_day", "last_day"), "str", "role", {}, "Milestone",
         True),
        ("milestones_by_instant", "list_milestones_by_instant", ("first_instant", "last_instant"), "int", "role", {},
         "Milestone", True),
        ("calendar", "get_calendar", ("first_day", "last_day"), "str", "time_zone", {"include_cards": True},
         "Calendar", False),
    ):
        operation = ir.operation(name)
        bindings = [binding for binding in ir.http if binding.operation == name]
        authority = operation.authority
        row = NamedType(name=result)
        returns = ListType(kind="list", items=row) if returns_list else row
        if (
            len(bindings) != 1 or operation.daemon_only or operation.returns != returns
            or authority is None or authority.access != "read" or authority.project_argument != "project_id"
        ):
            raise Unsupported(f"Unsupported Python project date query {name}")
        (binding,) = bindings
        query = [*bounds, filter_name, *flags]
        if (
            binding.method != "GET" or binding.response_mode != "envelope" or binding.body is not None
            or binding.path_parameters != ["project_id"] or binding.query != query
            or [parameter.name for parameter in operation.parameters] != ["project_id", *query]
        ):
            raise Unsupported(f"Unsupported Python project date query binding for {name}")
        parameters = []
        for parameter in operation.parameters[1:]:
            resolved, nullable = ir.resolve_type(parameter.type)
            type_name = SCALARS.get(resolved.kind)
            if parameter.name in flags:
                if type_name != "bool" or nullable or parameter.default != flags[parameter.name]:
                    raise Unsupported(f"Unsupported Python {name} query flag {parameter.name}")
                parameters.append({"name": parameter.name, "type": "bool", "default": flags[parameter.name]})
                continue
            optional = parameter.name == filter_name
            if (
                type_name != ("str" if optional else bound_type) or nullable != optional
                or ("default" in parameter.model_fields_set) != optional or parameter.default is not None
            ):
                raise Unsupported(f"Unsupported Python {name} query parameter {parameter.name}")
            spec = {"name": parameter.name, "type": type_name}
            if optional:
                spec.update(type=f"{type_name} | None", default=None)
            parameters.append(spec)
        adapters[key] = {
            "operation": name, "method": binding.method, "path": binding.path, "status": binding.status,
            "identity": "project_id", "path_parameters": binding.path_parameters, "query_parameters": parameters,
        }
        if returns_list:
            adapters[key]["returns_list"] = True
        if key == "calendar":
            # EmbeddedWorkspace returns the native calendar record directly.
            adapters[key]["native_response"] = False
    return adapters


def generate_python_adapter_spec(ir: ContractView) -> str:
    """Describe selected operations for the Python OpenAPI generation step."""
    adapters = {}
    for key, resource_name, identity, trait, role, query in (
        ("snapshot", "Card", "card_id", "versioned", "snapshot", ["oid"]),
        ("project_history", "Project", "project_id", "versioned", "list", ["limit", "cursor", "kind"]),
        ("list", "Card", "card_id", "versioned", "list", ["limit", "cursor"]),
        ("compare", "Card", "card_id", "versioned", "compare", ["to_oid", "from_oid", "mode"]),
        ("resource_history_list", "Resource", "resource_id", "versioned", "list", ["limit", "cursor"]),
        ("resource_history_snapshot", "Resource", "resource_id", "versioned", "snapshot", ["oid"]),
        ("resource_history_restore", "Resource", "resource_id", "versioned", "restore", ["oid"]),
        ("card_history_restore", "Card", "card_id", "versioned", "restore", ["oid"]),
        ("card_links", "Card", "card_id", "linkable", "links", ["include_deleted"]),
        ("card_link_add", "Card", "card_id", "linkable", "add_link", []),
        ("card_link_remove", "Card", "card_id", "linkable", "remove_link",
         ["target_type", "target_id", "kind", "target_project_id"]),
        ("card_attachments", "Card", "card_id", "linkable", "attachments", []),
        ("card_attach", "Card", "card_id", "linkable", "attach", []),
        ("card_detach", "Card", "card_id", "linkable", "detach", []),
        ("card_backlinks", "Card", "card_id", "linkable", "backlinks", ["scope", "include_deleted"]),
        ("resource_backlinks", "Resource", "resource_id", "linkable", "backlinks", ["include_deleted"]),
        ("ai_message_backlinks", "AiMessage", "message_id", "linkable", "backlinks", ["include_deleted"]),
        ("card_breadcrumbs", "Card", "card_id", "tree", "breadcrumbs", []),
        ("card_move", "Card", "card_id", "tree", "move", []),
        ("card_search", "Card", "card_id", "searchable", "search", ["project_id", "q", "limit", "offset"]),
        ("resource_search", "Resource", "resource_id", "searchable", "search", ["project_id", "q", "limit", "offset"]),
        ("card_trash", "Card", "card_id", "trashable", "trash", ["children"]),
        ("card_restore", "Card", "card_id", "trashable", "restore", []),
        ("project_tags", "Project", "project_id", "taggable", "tag_counts", []),
        ("card_tag_add", "Card", "card_id", "taggable", "add_tag", []),
        ("card_tag_remove", "Card", "card_id", "taggable", "remove_tag", []),
        ("card", "Card", "card_id", "standard", "read", []),
        ("card_page", "Card", "card_id", "standard", "list",
         ["parent", "tag", "order", "limit", "cursor", "include_content", "include_child_count", "card_type"]),
        ("card_create", "Card", "card_id", "standard", "create", []),
        ("card_update", "Card", "card_id", "standard", "update", []),
        ("card_milestones", "Milestone", "milestone_id", "nested", "list", []),
        ("card_milestone_create", "Milestone", "milestone_id", "nested", "create", []),
        ("card_milestone_update", "Milestone", "milestone_id", "nested", "update", []),
        ("card_milestone_delete", "Milestone", "milestone_id", "nested", "delete", []),
        ("resources", "Resource", "resource_id", "standard", "list", []),
        ("resource", "Resource", "resource_id", "standard", "read", []),
        ("resource_create", "Resource", "resource_id", "standard", "create", []),
        ("resource_update", "Resource", "resource_id", "standard", "update", []),
        ("resource_delete", "Resource", "resource_id", "standard", "delete", []),
        ("storage_locations", "ProjectStorageLocation", "location_id", "standard", "list", ["project_id"]),
        ("storage_location", "ProjectStorageLocation", "location_id", "standard", "read", []),
        ("storage_location_create", "ProjectStorageLocation", "location_id", "standard", "create", []),
        ("storage_location_update", "ProjectStorageLocation", "location_id", "standard", "update", []),
        ("storage_location_delete", "ProjectStorageLocation", "location_id", "standard", "delete", []),
    ):
        matches = [
            (operation, resource) for operation in ir.operations
            if (resource := operation.resource_operation) is not None
            and (resource.resource, resource.trait, resource.role) == (resource_name, trait, role)
        ]
        subject = f"{trait.title()} {resource_name} {role}"
        if len(matches) != 1:
            raise Unsupported(f"Python needs exactly one {subject} operation")
        [(operation, resource)] = matches
        bindings = [binding for binding in ir.http if binding.operation == operation.name]
        storage_list = key == "storage_locations"
        message_backlinks = key == "ai_message_backlinks"
        raw_response = storage_list or message_backlinks
        if len(bindings) != 1 or operation.daemon_only != raw_response:
            raise Unsupported(f"Unsupported HTTP and native bindings for Python {subject}")
        (binding,) = bindings
        returns = operation.returns
        returns_list = isinstance(returns, ListType)
        result = returns.items if returns_list else returns
        if message_backlinks:
            expected = ListType(kind="list", items=NamedType(name="CardLink"))
            if (
                not isinstance(returns, NamedType)
                or returns.arguments
                or ir.record(returns.name).field("data").type != expected
            ):
                raise Unsupported(f"Python {subject} needs a response with data: list[CardLink]")
            returns_list = True
            result = expected.items
        authority = operation.authority
        move = role == "move"
        search = role == "search"
        nested = trait == "nested"
        card_page = key == "card_page"
        standard_collection = trait == "standard" and role in {"list", "create"}
        storage = resource_name == "ProjectStorageLocation"
        taggable = trait == "taggable"
        method = {
            "move": "POST", "restore": "POST", "trash": "DELETE",
            "create": "POST", "update": "PATCH", "delete": "DELETE",
            "add_link": "POST", "remove_link": "DELETE",
            "add_tag": "PUT", "remove_tag": "DELETE",
            "attach": "PUT", "detach": "DELETE",
        }.get(role, "GET")
        body_parameter = {
            "card_move": "move", "card_create": "card", "card_update": "update",
            "card_milestone_create": "milestone", "card_milestone_update": "update",
            "resource_create": "resource", "resource_update": "update",
            "storage_location_create": "request", "storage_location_update": "request",
            "card_link_add": "link",
        }.get(key)
        expect_list = role in {
            "links", "backlinks", "breadcrumbs", "search", "remove_link", "attachments", "attach", "detach", "tag_counts",
        } or key == "resources"
        access = "read" if method == "GET" else "write"
        if (trait, role) == ("versioned", "restore") or key == "resource_delete":
            access = "full"
        valid_authority = (
            authority is None if storage or message_backlinks else
            authority is not None and authority.access == access and authority.project_argument == "project_id"
        )
        path_parameters = [] if search else ["project_id", resource.identity]
        if storage:
            path_parameters = [] if standard_collection else [resource.identity]
        elif message_backlinks:
            path_parameters = [resource.identity]
        elif nested:
            parent = resource.parent
            if parent is None:
                raise Unsupported(f"Python {subject} needs a declared parent")
            path_parameters = [*parent.collection_parameters, parent.identity]
            if role in {"update", "delete"}:
                path_parameters.append(resource.identity)
            expect_list = role in {"list", "delete"}
        elif identity == "project_id" or standard_collection:
            path_parameters = ["project_id"]
        elif taggable:
            path_parameters.append("tag")
        elif role in {"attach", "detach"}:
            path_parameters.append("resource_id")
        if (
            binding.method != method
            or binding.response_mode != ("raw" if raw_response else "envelope")
            or binding.body != body_parameter
            or not valid_authority
            or resource.identity != identity
            or binding.path_parameters != path_parameters
            or binding.query != query or not isinstance(result, NamedType)
            or (result.arguments and not card_page)
            or returns_list != expect_list
        ):
            raise Unsupported(f"Unsupported Python {subject} binding")
        ir.record(result.name)
        adapter = {
            "operation": operation.name, "method": binding.method, "path": binding.path,
            "status": binding.status, "identity": identity,
        }
        if returns_list:
            adapter["returns_list"] = True
        if path_parameters != ["project_id", identity] and not search:
            adapter["path_parameters"] = path_parameters
        if message_backlinks:
            adapter["daemon_only"] = True
        if storage_list:
            if result.name != "StorageLocationListResponse":
                raise Unsupported("Python storage listing needs the preferred-location response")
            adapter.update(returns_list=True, return_envelope=True)
        if card_page:
            order = operation.parameter("order")
            limit = operation.parameter("limit").default
            if (
                annotation(result) != "Page[CardListItem]"
                or not isinstance(order.type, LiteralType)
                or set(order.type.values) != {"card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"}
                or order.default != "card_id_asc"
                or type(limit) is not int
                or any(
                    "default" not in operation.parameter(name).model_fields_set or operation.parameter(name).default is not None
                    for name in ("parent", "tag", "cursor", "card_type")
                )
                or any(operation.parameter(name).default is not False for name in ("include_content", "include_child_count"))
            ):
                raise Unsupported("Unsupported Python Card page result or query defaults")
            card_type, nullable = ir.resolve_type(operation.parameter("card_type").type)
            if not isinstance(card_type, LiteralType) or not nullable:
                raise Unsupported("Python Card listing needs nullable card types")
            adapter.update(order_values=order.type.values, order_default=order.default, limit=limit,
                           card_type_values=card_type.values)
        if (trait, role) == ("versioned", "restore") and "default" in operation.parameter("oid").model_fields_set:
            raise Unsupported(f"Python {subject} needs a required revision")
        if trait == "versioned" and role == "list":
            limit = operation.parameter("limit").default
            if type(limit) is not int or operation.parameter("cursor").default is not None:
                raise Unsupported(f"Python {subject} needs an integer limit and nullable cursor defaults")
            adapter["limit"] = limit
        if key == "project_history":
            kind = operation.parameter("kind")
            kind_type, nullable = ir.resolve_type(kind.type)
            if not isinstance(kind_type, LiteralType) or not nullable or kind.default is not None:
                raise Unsupported("Python Project history needs a nullable object kind")
            adapter["kinds"] = kind_type.values
        if role == "compare":
            mode = operation.parameter("mode")
            if (
                not isinstance(mode.type, LiteralType) or set(mode.type.values) != {"since", "change"}
                or mode.default != "since"
                or "default" in operation.parameter("to_oid").model_fields_set
                or "default" not in operation.parameter("from_oid").model_fields_set
                or operation.parameter("from_oid").default is not None
            ):
                raise Unsupported("Python Card history compare needs a destination revision and the since/change modes")
            adapter["modes"] = mode.type.values
            adapter["mode_default"] = mode.default
        if move:
            body = operation.parameter("move")
            if not isinstance(body.type, NamedType) or body.type.arguments or "default" in body.model_fields_set:
                raise Unsupported("Python Tree moves need a required request record")
            intent = ir.record(body.type.name).field("intent")
            if not isinstance(intent.type, LiteralType) or intent.omittable or "default" in intent.model_fields_set:
                raise Unsupported("Python Tree moves need a required intent enum")
            adapter["intents"] = intent.type.values
        if search:
            limit = operation.parameter("limit").default
            offset = operation.parameter("offset").default
            if type(limit) is not int or type(offset) is not int:
                raise Unsupported(f"Python {subject} needs integer limit and offset defaults")
            adapter.update(limit=limit, offset=offset)
        if role == "trash":
            children = operation.parameter("children")
            if (
                not isinstance(children.type, LiteralType)
                or set(children.type.values) != {"promote", "trash_subtree"}
                or children.default != "promote"
            ):
                raise Unsupported("Python Card trash needs promote and trash_subtree child policies")
            adapter["policies"] = children.type.values
            adapter["policy_default"] = children.default
        if role in {"links", "backlinks"}:
            include_deleted = operation.parameter("include_deleted")
            if message_backlinks:
                if (
                    not isinstance(include_deleted.type, LiteralType)
                    or set(include_deleted.type.values) != {0, 1}
                    or "default" not in include_deleted.model_fields_set
                    or include_deleted.default is not None
                ):
                    raise Unsupported(f"Python {subject} needs optional 0 and 1 include_deleted values")
                adapter["include_deleted_values"] = include_deleted.type.values
            elif include_deleted.type.kind != "bool" or include_deleted.default is not False:
                raise Unsupported(f"Python {subject} needs include_deleted to default to false")
            if "scope" in query:
                scope = operation.parameter("scope")
                if (
                    not isinstance(scope.type, LiteralType)
                    or set(scope.type.values) != {"local", "external", "all_available"}
                    or scope.default != "local"
                ):
                    raise Unsupported("Python Card backlinks need local, external and all_available scopes")
                adapter["scopes"] = scope.type.values
                adapter["scope_default"] = scope.default
        if role in {"add_link", "remove_link"}:
            target_types = ir.alias("LinkTargetType")
            if not isinstance(target_types, LiteralType):
                raise Unsupported("Python Card link writes need a target type enum")
            adapter["target_types"] = target_types.values
        if role == "remove_link" and (
            operation.parameter("kind").default != "ref"
            or "default" not in operation.parameter("target_project_id").model_fields_set
            or operation.parameter("target_project_id").default is not None
        ):
            raise Unsupported("Python Card link removal needs ref and local project defaults")
        adapters[key] = adapter
    adapters.update(project_date_query_adapters(ir))
    return json.dumps(adapters, indent=2) + "\n"


def generate_python_workspace(ir: ContractView) -> str:
    operations = [ir.operation(name) for name in OPERATIONS]
    lines = [
        '"""Generated from the Holder contract. Run make -C contract update."""',
        "",
        "from typing import Literal, NotRequired, Protocol, TypedDict",
        "",
    ]
    for name in ("ProjectId", "ProjectName", "GitRemoteUrl", "PrivacyMode", "CardId", "CardRevision", "Tag", "TrashItemType", "LinkKind", "LinkTargetType", "LinkTargetId", "IdentityId", "MilestoneId", "MilestoneRole", "Day", "DateTime", "MilestoneText", "ResourceId", "ResourceType", "ResourceMetadata", "LocationId", "LocationProvider", "LocationConfiguration", "RevisionRef", "HistoryObjectKind"):
        lines.append(f"{name} = {annotation(ir.alias(name))}")
    order = next(parameter.type for parameter in ir.operation("list_projects").parameters if parameter.name == "order")
    lines.append(f"ProjectListOrder = {annotation(order)}")
    for name in ("CardMetadata", "CardBreadcrumb", "TagOccurrence", "CardPrompt", "CardListItem", "Card", "NewCard", "CardUpdate", "CardMove", "Page", "Project", "ProjectUpdate", "TrashItem", "TrashDeleteResult", "TagCount", "CardReferenceResolveRequest", "CardReferenceCandidate", "CardReferenceResolveData", "SearchCard", "SearchPdfPage", "SearchTextRange", "SearchPdfMatch", "SearchResource", "Link", "NewLink", "LinkKindLabels", "MilestoneDate", "MilestonePerson", "MilestoneResolution", "Milestone", "NewMilestone", "MilestoneUpdate", "CalendarMilestone", "Calendar", "AssetPlacement", "ResourceAsset", "Resource", "NewResource", "ResourceUpdate", "AssetImport", "ProjectStorageLocation", "HistoryAttribution", "HistoryAuthor", "CardHistorySave", "CardHistoryEntry", "CardHistoryPage", "CardHistoryVersion", "CardHistorySnapshot", "CardHistoryDiffLine", "CardHistoryComparison", "CardHistoryRestoreResult", "HistoryAffectedPath", "HistoryAffectedObject", "ProjectActivity", "ProjectHistoryPage", "ResourceHistoryRevision", "ResourceHistoryPage", "ResourceHistoryMetadata", "ResourceHistorySnapshot", "ResourceHistoryRestoreResult"):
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
